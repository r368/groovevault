#include "HarmonyBus.h"
#include <cstring>

namespace hm
{
    static_assert (std::atomic<std::uint64_t>::is_always_lock_free, "the bus needs lock-free 64-bit atomics");
    static_assert (std::atomic<std::uint32_t>::is_always_lock_free, "the bus needs lock-free 32-bit atomics");
    static_assert (sizeof (std::atomic<std::uint64_t>) == 8 && sizeof (std::atomic<std::uint32_t>) == 4,
                   "atomics must have plain layout to be shared between plugin binaries");

    const char* roleName (SourceRole r)
    {
        switch (r)
        {
            case SourceRole::Auto:   return "Auto";
            case SourceRole::Bass:   return "Bass";
            case SourceRole::Guitar: return "Guitar";
            case SourceRole::Keys:   return "Keys";
            case SourceRole::Pad:    return "Pad";
            case SourceRole::Lead:   return "Lead";
            case SourceRole::Vocal:  return "Vocal";
            case SourceRole::Other:  return "Other";
            case SourceRole::Count:  break;
        }
        return "Other";
    }

    juce::File HarmonyBus::defaultFile()
    {
        return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("RedMedia_HarmonyBus_v1.bin");
    }

    HarmonyBus::HarmonyBus (const juce::File& f)
    {
        const auto file = f == juce::File() ? defaultFile() : f;
        const auto size = (juce::int64) sizeof (BusBlock);

        // Make sure the file exists and is big enough. Appending zeros is safe even if
        // another instance already has it mapped.
        if (! file.existsAsFile() || file.getSize() < size)
        {
            file.getParentDirectory().createDirectory();
            const auto existing = file.existsAsFile() ? file.getSize() : (juce::int64) 0;
            juce::FileOutputStream out (file);   // opens at the end of the file
            if (out.openedOk() && existing < size)
            {
                juce::HeapBlock<char> zeros ((size_t) (size - existing), true);
                out.write (zeros.getData(), (size_t) (size - existing));
                out.flush();
            }
        }

        map = std::make_unique<juce::MemoryMappedFile> (file, juce::Range<juce::int64> (0, size),
                                                        juce::MemoryMappedFile::readWrite, false);
        if (map->getData() == nullptr || (juce::int64) map->getSize() < size)
        {
            map.reset();
            return;
        }

        block = static_cast<BusBlock*> (map->getData());
        if (block->magic.load() != BusBlock::magicValue || block->version.load() != BusBlock::versionValue)
        {
            // Fresh (all zero) or an old layout: (re)initialise. Zeroed memory is a valid empty bus.
            std::uint32_t expected = block->magic.load();
            if (block->magic.compare_exchange_strong (expected, BusBlock::magicValue))
            {
                for (int i = 0; i < BusBlock::numSlots; ++i)
                    block->slots[i].owner.store (0);
                block->version.store (BusBlock::versionValue);
            }
        }

        juce::Random r;
        do { myId = (std::uint64_t) r.nextInt64(); } while (myId == 0);
    }

    HarmonyBus::~HarmonyBus() = default;

    BusSlot* HarmonyBus::slotPtr (int i) const noexcept
    {
        if (block == nullptr || i < 0 || i >= BusBlock::numSlots) return nullptr;
        return &block->slots[i];
    }

    int HarmonyBus::claimSlot()
    {
        if (block == nullptr) return -1;
        const auto now = nowMs();
        for (int pass = 0; pass < 2; ++pass)
        {
            for (int i = 0; i < BusBlock::numSlots; ++i)
            {
                auto& s = block->slots[i];
                auto cur = s.owner.load();
                // Pass 0: free slots. Pass 1: slots whose owner vanished (crashed or the DAW closed) 10 s ago.
                const bool takeable = pass == 0 ? cur == 0 : (now - s.heartbeatMs.load()) > 10000;
                if (! takeable) continue;
                if (s.owner.compare_exchange_strong (cur, myId + (std::uint64_t) i))
                {
                    s.notes[0].store (0); s.notes[1].store (0);
                    s.flags.store (0); s.role.store (0); s.colour.store (0);
                    s.heartbeatMs.store (now);
                    return i;
                }
            }
        }
        return -1;
    }

    void HarmonyBus::releaseSlot (int slot)
    {
        if (auto* s = slotPtr (slot))
        {
            s->notes[0].store (0); s->notes[1].store (0);
            s->heartbeatMs.store (0);
            s->owner.store (0);
        }
    }

    void HarmonyBus::publishNotes (int slot, const std::bitset<128>& notes) noexcept
    {
        if (auto* s = slotPtr (slot))
        {
            std::uint64_t lo = 0, hi = 0;
            for (int i = 0; i < 64; ++i)
            {
                if (notes[(size_t) i])      lo |= (1ull << i);
                if (notes[(size_t) i + 64]) hi |= (1ull << i);
            }
            s->notes[0].store (lo, std::memory_order_relaxed);
            s->notes[1].store (hi, std::memory_order_relaxed);
            s->heartbeatMs.store (nowMs(), std::memory_order_release);
        }
    }

    void HarmonyBus::heartbeat (int slot) noexcept
    {
        if (auto* s = slotPtr (slot))
            s->heartbeatMs.store (nowMs(), std::memory_order_release);
    }

    void HarmonyBus::setName (int slot, const juce::String& name)
    {
        auto* s = slotPtr (slot);
        if (s == nullptr) return;
        char buf[32] = {};
        name.copyToUTF8 (buf, sizeof (buf) - 1);
        std::uint64_t words[4];
        std::memcpy (words, buf, sizeof (words));
        s->nameSeq.fetch_add (1);
        for (int i = 0; i < 4; ++i) s->name[i].store (words[i]);
        s->nameSeq.fetch_add (1);
    }

    void HarmonyBus::setRole (int slot, SourceRole r) noexcept
    {
        if (auto* s = slotPtr (slot)) s->role.store ((std::uint32_t) r);
    }

    void HarmonyBus::setMuted (int slot, bool muted) noexcept
    {
        if (auto* s = slotPtr (slot)) s->flags.store (muted ? 1u : 0u);
    }

    void HarmonyBus::setColour (int slot, juce::uint32 argb) noexcept
    {
        if (auto* s = slotPtr (slot)) s->colour.store (argb);
    }

    juce::Array<SourceSnapshot> HarmonyBus::readSources (int staleMs) const
    {
        juce::Array<SourceSnapshot> out;
        if (block == nullptr) return out;
        const auto now = nowMs();
        for (int i = 0; i < BusBlock::numSlots; ++i)
        {
            const auto& s = block->slots[i];
            if (s.owner.load() == 0) continue;
            if (now - s.heartbeatMs.load (std::memory_order_acquire) > staleMs) continue;

            SourceSnapshot snap;
            snap.slot = i;
            snap.role = (SourceRole) juce::jmin ((std::uint32_t) SourceRole::Other, s.role.load());
            snap.muted = (s.flags.load() & 1u) != 0;
            snap.colour = s.colour.load();
            const auto lo = s.notes[0].load (std::memory_order_relaxed);
            const auto hi = s.notes[1].load (std::memory_order_relaxed);
            for (int b = 0; b < 64; ++b)
            {
                if (lo & (1ull << b)) snap.notes.set ((size_t) b);
                if (hi & (1ull << b)) snap.notes.set ((size_t) b + 64);
            }

            // Seqlock read of the name; give up after a few tries (it only changes on rename).
            for (int attempt = 0; attempt < 4; ++attempt)
            {
                const auto seq0 = s.nameSeq.load();
                if (seq0 & 1u) continue;
                std::uint64_t words[4];
                for (int w = 0; w < 4; ++w) words[w] = s.name[w].load();
                if (s.nameSeq.load() != seq0) continue;
                char buf[33] = {};
                std::memcpy (buf, words, 32);
                snap.name = juce::String::fromUTF8 (buf);
                break;
            }
            if (snap.name.isEmpty())
                snap.name = "Track " + juce::String (i + 1);
            out.add (snap);
        }
        return out;
    }
}
