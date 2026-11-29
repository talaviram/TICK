/*
  ==============================================================================

    ManageSamplesView.cpp
    Created: 2 Oct 2020 12:44:40pm
    Author:  Tal Aviram

  ==============================================================================
*/

#include "ManageSamplesView.h"
#include "DialogComponent.h"
#include "JUX/components/ListBoxMenu.h"
#include "LookAndFeel.h"
#include "utils/UtilityFunctions.h"

ManageSamplesView::ManageSamplesView (SamplesPaint& paint, TickSettings& settings)
    : state (settings), editSection (*this), samplesPaint (paint)
{
    using namespace juce;

    addAndMakeVisible (editSection);
    addAndMakeVisible (closeButton);

    invalidateSampleCells();
    samplesPaint.addChangeListener (this);
}

ManageSamplesView::~ManageSamplesView()
{
    samplesPaint.removeChangeListener (this);
}

void ManageSamplesView::updateSelection (const int index)
{
    lastSelection = index;
    editSection.setSelectedSample (state.getSample (index));
    repaint();
}

void ManageSamplesView::invalidateSampleCells()
{
    resized();
    updateSelection (lastSelection);
}

void ManageSamplesView::resized()
{
    constexpr auto topZoneHeight = 30;
    constexpr auto reducedArea = 4;
    constexpr auto editViewHeight = 150;
    closeButton.setBounds (getLocalBounds().removeFromTop (topZoneHeight).removeFromRight (topZoneHeight).reduced (reducedArea));
    auto area = getLocalBounds().reduced (8, 0);
    area.removeFromTop (topZoneHeight);
    editSection.setBounds (area.removeFromBottom (editViewHeight));
}

void ManageSamplesView::paint (juce::Graphics& g)
{
    Path p;
    p.addRoundedRectangle (0, 0, getWidth(), getHeight(), 5.0f, 5.0f, true, true, false, false);
    g.setColour (juce::Colours::black);
    g.fillPath (p);
    samplesPaint.drawTick (g, getLocalBounds().reduced (10), lastSelection, 1.0, TickLookAndFeel::sampleColour (lastSelection));
}

void ManageSamplesView::changeListenerCallback (juce::ChangeBroadcaster*)
{
    invalidateSampleCells();
}

/// EditSection
ManageSamplesView::EditSection::EditSection (ManageSamplesView& view)
    : owner (view)
{
    name.setFont (getLookAndFeel().getPopupMenuFont());
    name.setJustificationType (juce::Justification::centred);
    volume.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    volume.setRange (0.1f, 2.0f);
    volume.onValueChange = [this]
    {
        owner.state.setSampleGain (owner.lastSelection, selectedSampleId, static_cast<float> (volume.getValue()));
        owner.repaint();
    };
    range.setSliderStyle (juce::Slider::TwoValueHorizontal);
    range.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    range.onValueChange = [this]
    {
        owner.state.setSampleRange (owner.lastSelection, selectedSampleId, range.getMinValue(), range.getMaxValue());
        owner.repaint();
    };

    addAndMakeVisible (name);
    addAndMakeVisible (volume);
    addAndMakeVisible (range);
}

void ManageSamplesView::EditSection::setSelectedSample (const std::optional<TickSettings::SampleInfo>& sample)
{
    selectedSampleId = 0;
    setVisible (sample.has_value());
    if (sample)
    {
        name.setText (sample->name, juce::dontSendNotification);
        range.setRange (0.0, sample->length);
        range.setPopupMenuEnabled (true);
        range.setMinAndMaxValues (sample->start, sample->end, juce::dontSendNotification);
        volume.setValue (sample->gain, juce::dontSendNotification);
        selectedSampleId = sample->id;
    }
}

void ManageSamplesView::EditSection::resized()
{
    auto area = getLocalBounds();
    {
        auto topArea = area.removeFromTop (40);
        name.setBounds (topArea);
    }
    range.setBounds (area.removeFromBottom (40));
    volume.setBounds (area.removeFromBottom (40));
}

void ManageSamplesView::EditSection::paint (juce::Graphics& g)
{
    auto gradientFill = juce::ColourGradient (juce::Colours::black.withAlpha (0.3F), 0, 0, juce::Colours::darkgrey.withAlpha (0.3F), 0, getLocalBounds().getCentreY(), false);
    g.setGradientFill (gradientFill);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 3.0f);
    g.setColour (juce::Colours::white.withAlpha (0.4f));
}

ManageSamplesView::CloseButton::CloseButton()
    : juce::Button ("CloseButton")
{
}

void ManageSamplesView::CloseButton::paintButton (juce::Graphics& g, bool /*shouldDrawButtonAsHighlighted*/, bool /*shouldDrawButtonAsDown*/)
{
    g.setColour (juce::Colours::grey.withAlpha (0.6f));
    g.fillEllipse (getLocalBounds().toFloat());
    g.setColour (juce::Colours::white);
    constexpr auto pad = 6;
    g.drawLine (pad, pad, getWidth() - pad, getHeight() - pad, 1.5f);
    g.drawLine (pad, getHeight() - pad, getWidth() - pad, pad, 1.5f);
}
