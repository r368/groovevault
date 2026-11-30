#pragma once

// HarmonyBus: how every "GrooveVault Harmony Link" instance shares the notes it hears
// with the "GrooveVault Harmony" window.
//
// A DAW never lets one plugin read another track's MIDI. So each Link instance writes the
// notes currently held on its track into a small block of shared memory (a memory-mapped
// file in the temp folder), and the Harmony instance reads all of them ~30 times a second.
// Everything in the block is a lock-free atomic, so the audio thread never waits.

#include <juce_core/juce_core.h>
#include <atomic>
#include <bitset>
#include <cstdint>

namespace hm
{
    enum class SourceRole : std::uint32_t { Auto = 0, Bass, Guitar, Keys, Pad, Lead, Vocal, Other, Count };
    const char* roleName (SourceRole r);

    struct BusSlot
    {
        std::atomic<std::uint64_t> owner;        // 0 = free, else a random id of the writing instance
        std::atomic<std::int64_t>  heartbeatMs;  // wall clock of the last write
        std::atomic<std::uint64_t> notes[2];     // 128 held-note bits
        std::atomic<std::uint32_t> role;
        std::atomic<std::uint32_t> flags;        // bit 0: muted (don't count these notes)
        std::atomic<std::uint32_t> nameSeq;      // odd while the name is being rewritten
        std::atomic<std::uint64_t> name[4];      // 32 bytes of UTF-8, zero padded
        std::atomic<std::uint32_t> colour;       // ARGB tag colour
        std::atomic<std::uint32_t> reserved[7];
    };

    struct BusBlock
    {
        static constexpr std::uint32_t magicValue = 0x48524d42;   // "HRMB"
        static constexpr std::uint32_t versionValue = 1;
        static constexpr int numSlots = 64;

        std::atomic<std::uint32_t> magic;
        std::atomic<std::uint32_t> version;
        std::atomic<std::uint32_t> reserved[14];
        BusSlot slots[numSlots];
    };

    struct SourceSnapshot
    {
        int slot = -1;
        juce::String name;
        SourceRole role = SourceRole::Auto;
        juce::uint32 colour = 0;
        bool muted = false;
        std::bitset<128> notes;
    };

    class HarmonyBus
    {
    public:
        // Opens (or creates) the shared block. `file` defaults to %TEMP%/RedMedia_HarmonyBus_v1.bin.
        explicit HarmonyBus (const juce::File& file = {});
        ~HarmonyBus();

        bool isOpen() const noexcept { return block != nullptr; }

        // ---- writer side (Link) ----
        // Claims a slot; returns -1 if the bus is full or unavailable.
        int claimSlot();
        void releaseSlot (int slot);
        // Real-time safe.
        void publishNotes (int slot, const std::bitset<128>& notes) noexcept;
        void heartbeat (int slot) noexcept;
        void setName (int slot, const juce::String& name);
        void setRole (int slot, SourceRole r) noexcept;
        void setMuted (int slot, bool muted) noexcept;
        void setColour (int slot, juce::uint32 argb) noexcept;

        // ---- reader side (Harmony) ----
        // Every live source (heard from in the last `staleMs`).
        juce::Array<SourceSnapshot> readSources (int staleMs = 1500) const;

        static juce::File defaultFile();
        static std::int64_t nowMs() noexcept { return juce::Time::currentTimeMillis(); }

    private:
        BusSlot* slotPtr (int i) const noexcept;
        std::unique_ptr<juce::MemoryMappedFile> map;
        BusBlock* block = nullptr;
        std::uint64_t myId = 0;
    };
}
