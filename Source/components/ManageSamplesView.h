/*
  ==============================================================================

    ManageSamplesView.h
    Created: 2 Oct 2020 12:44:40pm
    Author:  Tal Aviram

  ==============================================================================
*/

#pragma once

#include "utils/SamplesPaint.h"

namespace jux
{
    class ListBoxMenu;
}

class ManageSamplesView
    : public juce::Component,
      juce::ChangeListener
{
public:
    ManageSamplesView (SamplesPaint&, TickSettings&);
    ~ManageSamplesView() override;

    void resized() override;
    void paint (juce::Graphics& g) override;

    struct CloseButton : juce::Button
    {
        CloseButton();
        void paintButton (juce::Graphics&, bool, bool);
    } closeButton;
    void updateSelection (int index);

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;

    void invalidateSampleCells();

    struct EditSection : juce::Component
    {
        explicit EditSection (ManageSamplesView&);
        void setSelectedSample (const std::optional<TickSettings::SampleInfo>&);
        void resized() override;
        void paint (juce::Graphics&) override;

        ManageSamplesView& owner;
        uint64_t selectedSampleId = 0;
        juce::Label name;
        juce::Slider volume;
        juce::Slider range;
    };

    TickSettings& state;
    int lastSelection { -1 };

    EditSection editSection;

    SamplesPaint& samplesPaint;
};
