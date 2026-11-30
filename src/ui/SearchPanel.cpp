#include "SearchPanel.h"
#include <cmath>

namespace gv
{
    // ------------------------------------------------------------- PatternGrid
    juce::Rectangle<float> PatternGrid::cellBounds (int lane, int step) const
    {
        const float w = (float) (getWidth() - labelWidth) / (float) query.numSteps();
        const float h = (float) getHeight() / (float) numSearchLanes;
        return { (float) labelWidth + w * (float) step, h * (float) lane, w, h };
    }

    bool PatternGrid::cellAt (juce::Point<int> p, int& lane, int& step) const
    {
        if (p.x < labelWidth || p.y < 0 || p.y >= getHeight() || p.x >= getWidth())
            return false;
        lane = juce::jlimit (0, numSearchLanes - 1, p.y * numSearchLanes / juce::jmax (1, getHeight()));
        step = juce::jlimit (0, query.numSteps() - 1,
                             (p.x - labelWidth) * query.numSteps() / juce::jmax (1, getWidth() - labelWidth));
        return true;
    }

    void PatternGrid::paint (juce::Graphics& g)
    {
        g.fillAll (theme::panel);
        const int n = query.numSteps();

        for (int lane = 0; lane < numSearchLanes; ++lane)
        {
            const auto rowH = (float) getHeight() / (float) numSearchLanes;
            g.setColour (theme::dimText);
            g.setFont (juce::FontOptions (12.5f));
            g.drawText (searchLaneName (lane), juce::Rectangle<float> (4.0f, rowH * (float) lane, (float) labelWidth - 8.0f, rowH),
                        juce::Justification::centredLeft);

            for (int s = 0; s < n; ++s)
            {
                auto c = cellBounds (lane, s).reduced (1.5f);
                const bool beatStart = s % 4 == 0;
                if (query.get (lane, s))
                {
                    g.setColour (lane <= 1 ? theme::accent : theme::accent.withSaturation (0.55f).brighter (0.1f));
                    g.fillRoundedRectangle (c, 3.0f);
                }
                else
                {
                    g.setColour (beatStart ? theme::panelHi.brighter (0.12f) : theme::panelHi);
                    g.fillRoundedRectangle (c, 3.0f);
                }
            }
        }

        // Bar line between bar 1 and 2, and beat numbers on hover-free top edge
        if (query.bars > 1)
        {
            const auto x = cellBounds (0, 16).getX();
            g.setColour (theme::accent.withAlpha (0.8f));
            g.fillRect (x - 1.0f, 0.0f, 2.0f, (float) getHeight());
        }
    }

    void PatternGrid::mouseDown (const juce::MouseEvent& e)
    {
        int lane = 0, step = 0;
        if (e.x < labelWidth)
        {
            const int l = juce::jlimit (0, numSearchLanes - 1, e.y * numSearchLanes / juce::jmax (1, getHeight()));
            if (onAuditionLane) onAuditionLane (l);
            return;
        }
        if (! cellAt (e.getPosition(), lane, step))
            return;
        painting = true;
        paintValue = ! query.get (lane, step);
        query.set (lane, step, paintValue);
        changed = true;
        if (paintValue && onAuditionLane) onAuditionLane (lane);
        repaint();
    }

    void PatternGrid::mouseDrag (const juce::MouseEvent& e)
    {
        int lane = 0, step = 0;
        if (! painting || ! cellAt (e.getPosition(), lane, step))
            return;
        if (query.get (lane, step) != paintValue)
        {
            query.set (lane, step, paintValue);
            changed = true;
            repaint();
        }
    }

    void PatternGrid::mouseUp (const juce::MouseEvent&)
    {
        painting = false;
        if (changed && onChange) onChange();
        changed = false;
    }

    // ------------------------------------------------------------- SearchPanel
    SearchPanel::SearchPanel (GrooveVaultProcessor& p) : processor (p)
    {
        grid.query = processor.searchQuery;
        grid.onChange = [this] { status.clear(); queryChanged(); };
        grid.onAuditionLane = [this] (int lane) { processor.auditionInternalNote (internalNoteForSearchLane (lane)); };
        addAndMakeVisible (grid);

        barsBox.addItem ("1 bar", 1);
        barsBox.addItem ("2 bars", 2);
        barsBox.setSelectedId (grid.query.bars, juce::dontSendNotification);
        barsBox.onChange = [this]
        {
            auto q = grid.query;
            const int newBars = barsBox.getSelectedId();
            if (newBars == 2 && q.bars == 1)
                for (auto& s : q.steps) s = (s & 0xffffu) | ((s & 0xffffu) << 16);   // copy bar 1 into bar 2
            q.bars = newBars;
            setQuery (q, {});
        };
        addAndMakeVisible (barsBox);

        addAndMakeVisible (clearButton);
        clearButton.onClick = [this]
        {
            GrooveQuery q;
            q.bars = grid.query.bars;
            setQuery (q, {});
        };

        addAndMakeVisible (captureButton);
        captureButton.setClickingTogglesState (false);
        captureButton.setTooltip ("Put GrooveVault on the track with your drum clip, press this, then play the DAW. "
                                  "The first bar(s) the clip plays fill the grid.");
        captureButton.onClick = [this] { if (capturing) { finishCapture(); } else startCapture(); };

        addAndMakeVisible (loadButton);
        loadButton.setTooltip ("Load a .mid clip (in Ableton: right-click the clip > Export MIDI Clip). You can also drop it here.");
        loadButton.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> ("Load a drum clip to search with",
                juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.mid;*.midi");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) loadClip (fc.getResult()); });
        };

        clipMapLabel.setColour (juce::Label::textColourId, theme::dimText);
        clipMapLabel.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (clipMapLabel);
        clipMapBox.setTooltip ("Which drum VST your clip was written for, so its notes land on the right rows.");
        clipMapBox.onChange = [this] { if (clipMapBox.getSelectedId() > 0) processor.converterSourceMap = clipMapBox.getText(); };
        addAndMakeVisible (clipMapBox);
        refreshMaps();

        halfDoubleToggle.setToggleState (processor.searchHalfDouble, juce::dontSendNotification);
        halfDoubleToggle.setTooltip ("Also show grooves that line up when played at half or double speed. "
                                     "Picking one sets Feel to Half-time or Double-time.");
        halfDoubleToggle.onClick = [this]
        {
            processor.searchHalfDouble = halfDoubleToggle.getToggleState();
            if (onQueryChanged) onQueryChanged();
        };
        addAndMakeVisible (halfDoubleToggle);

        startTimerHz (15);
    }

    SearchPanel::~SearchPanel()
    {
        processor.setCaptureArmed (false);
    }

    void SearchPanel::refreshMaps()
    {
        clipMapBox.clear (juce::dontSendNotification);
        int id = 1;
        for (auto& m : processor.getDrumMaps().getMaps())
            clipMapBox.addItem (m.name, id++);
        clipMapBox.setText (processor.converterSourceMap, juce::dontSendNotification);
        if (clipMapBox.getSelectedId() == 0) clipMapBox.setSelectedId (1, juce::dontSendNotification);
    }

    void SearchPanel::setQuery (const GrooveQuery& q, const juce::String& statusText)
    {
        grid.query = q;
        barsBox.setSelectedId (q.bars, juce::dontSendNotification);
        grid.repaint();
        if (statusText.isNotEmpty()) status = statusText;
        queryChanged();
    }

    void SearchPanel::queryChanged()
    {
        processor.searchQuery = grid.query;
        if (onQueryChanged) onQueryChanged();
        repaint (statusArea);
    }

    void SearchPanel::setResultCount (int n)
    {
        resultCount = n;
        repaint (statusArea);
    }

    int SearchPanel::laneForClipNote (int note) const
    {
        // The clip's own map first (e.g. a GetGood or Superior map), then plain GM.
        if (const auto* src = processor.getDrumMaps().find (processor.converterSourceMap))
        {
            Lane l;
            if (src->laneForNote (note, l))
                return searchLaneForInternalNote (internalNoteForLane (l));
        }
        return searchLaneForInternalNote (normaliseDrumNoteToGM (note));
    }

    void SearchPanel::loadClip (const juce::File& f)
    {
        ClipConverter clip;
        juce::String err;
        if (! clip.load (f, err))
        {
            status = err;
            repaint();
            return;
        }
        if (const auto* src = processor.getDrumMaps().find (processor.converterSourceMap))
            clip.autoAssign (*src);
        auto p = clip.buildPattern();
        if (p == nullptr)
        {
            status = "That clip has no drum notes GrooveVault recognises.";
            repaint();
            return;
        }
        const int bars = clip.getBars() >= 2 ? 2 : 1;
        setQuery (GrooveQuery::fromPattern (*p, bars), "Loaded the first " + juce::String (bars == 2 ? "2 bars" : "bar")
                                                           + " of " + f.getFileName() + ".");
    }

    // ------------------------------------------------------------- capture
    void SearchPanel::startCapture()
    {
        if (! processor.getHostState().hasHost.load())
        {
            status = "Capture needs a DAW. In the standalone app, use Load clip instead.";
            repaint();
            return;
        }
        std::vector<GrooveVaultProcessor::CapturedNote> discard;
        processor.drainCapturedNotes (discard);
        captured.clear();
        captureStart = -1.0;
        capturing = true;
        processor.setCaptureArmed (true);
        captureButton.setToggleState (true, juce::dontSendNotification);
        captureButton.setButtonText ("Stop capture");
        status = "Listening: play the DAW with your drum clip on this track (GrooveVault must be on that track).";
        repaint();
    }

    void SearchPanel::finishCapture()
    {
        processor.setCaptureArmed (false);
        processor.drainCapturedNotes (captured);
        capturing = false;
        captureButton.setToggleState (false, juce::dontSendNotification);
        captureButton.setButtonText ("Capture from track");

        if (captured.empty() || captureStart < 0.0)
        {
            status = "Nothing captured. Is GrooveVault on the same track as the clip, and was the DAW playing?";
            repaint();
            return;
        }

        const int bars = grid.query.bars;
        Pattern p;
        p.lengthBeats = bars * 4.0;
        for (auto& n : captured)
        {
            const double beat = n.ppq - captureStart;
            if (beat < -0.125 || beat >= p.lengthBeats - 0.125)
                continue;
            const int lane = laneForClipNote (n.note);
            if (lane < 0)
                continue;
            p.events.push_back ({ std::max (0.0, beat), true, internalNoteForSearchLane (lane), n.velocity });
        }
        captured.clear();
        const int bar = (int) std::lround (captureStart / 4.0) + 1;
        setQuery (GrooveQuery::fromPattern (p, bars),
                  "Captured bar " + juce::String (bar) + (bars == 2 ? "-" + juce::String (bar + 1) : juce::String()) + " from the track.");
    }

    void SearchPanel::timerCallback()
    {
        if (capturing)
        {
            processor.drainCapturedNotes (captured);
            if (captureStart < 0.0 && ! captured.empty())
            {
                double first = captured.front().ppq;
                for (auto& n : captured) first = std::min (first, n.ppq);
                captureStart = std::floor ((first + 0.125) / 4.0) * 4.0;   // bar the clip's first hit belongs to
                status = "Capturing...";
                repaint (statusArea);
            }

            const auto& hs = processor.getHostState();
            const double end = captureStart + grid.query.bars * 4.0;
            if (captureStart >= 0.0 && (hs.ppqPosition.load() >= end || ! hs.isPlaying.load()))
                finishCapture();
        }

        if (processor.getGrooveSearch().isIndexing())
            repaint (statusArea);
    }

    // ------------------------------------------------------------- layout
    void SearchPanel::paint (juce::Graphics& g)
    {
        g.fillAll (theme::panel);
        g.setColour (theme::dimText);
        g.setFont (juce::FontOptions (13.0f));
        g.drawText ("Click where you want kicks, snares and hats (drag to paint). Click a drum's name to hear it. "
                    "Matching grooves show below.", hintArea, juce::Justification::centredLeft, true);

        juce::String s;
        auto& gs = processor.getGrooveSearch();
        if (gs.isIndexing())
            s = "Reading the groove library for search... " + juce::String (juce::roundToInt (gs.getProgress() * 100.0f)) + "%";
        else if (grid.query.isEmpty())
            s = status.isNotEmpty() ? status : juce::String ("Put a few hits on the grid to search.");
        else
        {
            s = resultCount < 0 ? juce::String() : resultCount == 0 ? juce::String ("No close matches. Try fewer hits, or only kick and snare.")
                                                                    : juce::String (resultCount) + " matching grooves";
            if (status.isNotEmpty()) s = status + "  " + s;
        }
        g.setColour (capturing ? theme::accent : theme::text);
        g.drawText (s, statusArea, juce::Justification::centredLeft, true);
    }

    void SearchPanel::resized()
    {
        auto r = getLocalBounds().reduced (10, 6);
        auto row = r.removeFromTop (28);
        barsBox.setBounds (row.removeFromLeft (84));
        row.removeFromLeft (6);
        clearButton.setBounds (row.removeFromLeft (60));
        row.removeFromLeft (12);
        captureButton.setBounds (row.removeFromLeft (140));
        row.removeFromLeft (6);
        loadButton.setBounds (row.removeFromLeft (96));
        row.removeFromLeft (6);
        clipMapLabel.setBounds (row.removeFromLeft (86));
        clipMapBox.setBounds (row.removeFromLeft (juce::jmin (170, row.getWidth())));
        r.removeFromTop (2);
        hintArea = r.removeFromTop (20);
        auto bottom = r.removeFromBottom (24);
        halfDoubleToggle.setBounds (bottom.removeFromRight (juce::jmin (260, bottom.getWidth() / 2)));
        statusArea = bottom;
        r.removeFromBottom (2);
        grid.setBounds (r);
    }
}
