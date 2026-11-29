/*
  ==============================================================================

    EditBeatView.cpp
    Created: 2 Oct 2020 9:05:55am
    Author:  Tal Aviram

  ==============================================================================
*/

#include "EditBeatView.h"
#include "LookAndFeel.h"

#include "JUX/components/ListBoxMenu.h"
#include "utils/UtilityFunctions.h"

EditBeatView::EditBeatView (TickSettings& stateRef)
    : model (*this), fileChooser ("Import Audio", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.wav;*.wave;*.aif;*.aiff;*.mp3;*.flac", TickUtils::usePlatformDialog()
#if JUCE_IOS
                                                                                                                                                                     ,
                                  false,
                                  getTopLevelComponent() // AUv3 Sandbox requirement
#endif
                                  ),
      beatScrollBack ("back", juce::DrawableButton::ImageFitted),
      beatScrollForward ("fwd", juce::DrawableButton::ImageFitted),
      sampleIcon ("sampleIcon", juce::DrawableButton::ImageFitted),
      sampleSelection ("selectSample", juce::DrawableButton::ImageFitted),
      state (stateRef)

{
    currentColour = juce::Colours::pink;
    samplesList.setColour (juce::ListBox::ColourIds::backgroundColourId, juce::Colours::transparentBlack);
    samplesList.setRowHeight (40);
    samplesList.setModel (&model);
    addAndMakeVisible (samplesList);
    beatVolume.setColour (juce::Slider::ColourIds::backgroundColourId, juce::Colours::black);
    beatVolume.setColour (juce::Slider::ColourIds::trackColourId, currentColour.darker());
    beatVolume.setColour (juce::Slider::ColourIds::thumbColourId, currentColour);
    beatVolume.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    beatVolume.setRange (0.0, 1.0);
    beatVolume.onValueChange = [this]
    {
        if (! selection.empty())
            state.setBeatGain (selection.front(), static_cast<float> (beatVolume.getValue()));
    };

    hintText.setFont (juce::Font (30.0f));
    hintText.setJustificationType (juce::Justification::centred);
    hintText.setText ("Select beat(s) to Edit", juce::dontSendNotification);

    addChildComponent (beatLabel);
    addChildComponent (beatVolume);
    addChildComponent (hintText);

    const auto backArrow = jux::getArrowPath ({ 20, 20, 40, 40 }, 3, false, Justification::centred);
    const auto forwardArrow = jux::getArrowPath ({ 20, 20, 40, 40 }, 1, false, Justification::centred);
    juce::DrawablePath d;
    d.setStrokeFill (FillType (Colours::white));
    d.setStrokeType (PathStrokeType (1.0f, PathStrokeType::JointStyle::curved, PathStrokeType::EndCapStyle::rounded));
    d.setPath (backArrow);
    beatScrollBack.setImages (&d);
    d.setPath (forwardArrow);
    beatScrollForward.setImages (&d);
    beatScrollBack.setTitle ("Previous Sample");
    beatScrollForward.setTitle ("Next Sample");
    beatScrollBack.onClick = [this]
    {
        if (selection.empty())
            return;
        const auto availableBeats = state.getTransport().numerator;
        const auto idx = selection.front() - 1;
        updateSelection ({ (idx >= 0 ? idx : (int) (availableBeats - 1)) % availableBeats });
    };
    beatScrollForward.onClick = [this]
    {
        if (selection.empty())
            return;
        updateSelection ({ (selection.front() + 1) % state.getTransport().numerator });
    };

    addChildComponent (beatScrollBack);
    addChildComponent (beatScrollForward);

    updateSelection ({});

    state.addChangeListener (this);
}

EditBeatView::~EditBeatView()
{
    state.removeChangeListener (this);
}

void EditBeatView::resized()
{
    auto area = getLocalBounds();
    hintText.setBounds (getLocalBounds().reduced (10));
    {
        auto topSection = area.removeFromTop (40);
        beatScrollBack.setBounds (topSection.removeFromLeft (40).reduced (0, 10));
        beatScrollForward.setBounds (topSection.removeFromRight (40).reduced (0, 10));
        beatLabel.setBounds (topSection.removeFromLeft (80));
        beatVolume.setBounds (topSection.withTrimmedRight (30));
    }
    samplesList.setBounds (area.reduced (4));
}

void EditBeatView::visibilityChanged()
{
    if (! isVisible())
    {
        listboxMenu.reset();
    }
}

void EditBeatView::paint (juce::Graphics& g)
{
    if (auto* p = getParentComponent())
    {
        // when horizontal, top bar might overlap the top area which is too transparent.
        if (p->getHeight() <= getHeight())
        {
            g.setColour (Colours::black);
            g.fillRect (0, 0, getWidth(), 40);
        }
    }
    using namespace juce;
    Path background;
    background.addRoundedRectangle (0, 0, getWidth(), getHeight(), 6.0f, 6.0f, true, true, false, false);
    g.setGradientFill (ColourGradient (Colours::darkgrey.withBrightness (0.5f).withAlpha (0.2f), 0, 0, Colours::darkgrey.withAlpha (0.2f), 0, getLocalBounds().getCentreY(), false));
    g.fillPath (background);
    g.setColour (Colours::white.withAlpha (0.1f));
    g.strokePath (background, PathStrokeType (1.0f));
}

void EditBeatView::changeListenerCallback (juce::ChangeBroadcaster*)
{
    samplesList.updateContent();
    updateSelection (selection);
}

void EditBeatView::updateSelection (const std::vector<int>& newSelection)
{
    selection = newSelection;

    if (selection.empty())
    {
        beatScrollBack.setVisible (false);
        beatScrollForward.setVisible (false);
        if (onSampleSelected)
            onSampleSelected (-1);
        beatLabel.setVisible (false);
        beatVolume.setVisible (false);
        hintText.setVisible (true);
        samplesList.setVisible (false);
        return;
    }
    const auto assignment = state.getBeat (selection.front());
    currentColour = TickLookAndFeel::sampleColour (assignment.sample);

    beatScrollBack.setVisible (true);
    beatScrollForward.setVisible (true);

    beatVolume.setColour (juce::Slider::ColourIds::trackColourId, currentColour.darker());
    beatVolume.setColour (juce::Slider::ColourIds::thumbColourId, currentColour);

    beatLabel.setFont (juce::Font (20));
    beatLabel.setText ("Beat #" + juce::String (newSelection.front() + 1), juce::dontSendNotification);
    samplesList.setVisible (true);
    hintText.setVisible (false);
    const bool hasSample = assignment.sample < state.getSampleCount();
    if (hasSample)
    {
        beatVolume.setValue (assignment.gain, juce::dontSendNotification);
        samplesList.selectRow (assignment.sample);
        beatLabel.setVisible (true);
        beatVolume.setVisible (true);
    }
    else
    {
        samplesList.deselectAllRows();
        beatLabel.setVisible (false);
        beatVolume.setVisible (false);
    }
    if (onSampleSelected)
        onSampleSelected (hasSample ? assignment.sample : -1);
    if (onBeatUpdate)
        onBeatUpdate (selection);
}

void EditBeatView::refreshBeatGain()
{
    if (! selection.empty())
        beatVolume.setValue (state.getBeat (selection.front()).gain, juce::dontSendNotification);
}

/// SamplesModel
EditBeatView::SamplesModel::SamplesModel (EditBeatView& o)
    : owner (o)
{
}

int EditBeatView::SamplesModel::getNumRows()
{
    return owner.state.getSampleCount() + 1;
}

void EditBeatView::SamplesModel::paintListBoxItem (int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected)
{
    const auto sample = owner.state.getSample (rowNumber);
    if (! sample && rowNumber != owner.state.getSampleCount())
        return;
    if (rowIsSelected)
        g.fillAll (owner.currentColour);

    g.setColour (rowIsSelected ? juce::Colours::black.withAlpha (0.9f) : juce::Colours::white);
    g.setFont (juce::Font (30.0f));

    g.drawFittedText (sample ? sample->name : juce::String ("Add new sample..."), 20, 0, width - 20, height, juce::Justification::centredLeft, 1);
    if (! rowIsSelected)
    {
        g.setColour (juce::Colours::white.withAlpha (0.4f));
        g.drawHorizontalLine (height - 1, 20, width - 20);
    }
}

juce::Component* EditBeatView::SamplesModel::refreshComponentForRow (int rowNumber, bool /*isRowSelected*/, juce::Component* existingComponentToUpdate)
{
    if (existingComponentToUpdate == nullptr)
        existingComponentToUpdate = new SampleOption (owner);

    auto l = static_cast<SampleOption*> (existingComponentToUpdate);
    l->row = rowNumber;

    return existingComponentToUpdate;
}

EditBeatView::SamplesModel::SampleOption::SampleOption (EditBeatView& e) : owner (e)
{
}

void EditBeatView::SamplesModel::SampleOption::paint (juce::Graphics& g)
{
    using namespace juce;
    if (owner.model.isLastRow (row))
        return;

    {
        auto img = Drawable::createFromImageData (BinaryData::more_vert24px_svg, BinaryData::more_vert24px_svgSize);
        img->replaceColour (Colours::black, Colours::white);
        img->drawWithin (g, getLocalBounds().removeFromRight (getHeight()).reduced (10).toFloat(), RectanglePlacement::centred, 1.0f);
    }
}

void EditBeatView::SamplesModel::SampleOption::mouseDown (const juce::MouseEvent&)
{
    const auto sample = owner.state.getSample (row);
    if (! sample || owner.selection.empty())
        return;

    juce::PopupMenu menu;
    menu.addItem (1, "Edit Sample...");
    menu.addItem (2, "Replace Sample...");
    menu.addItem (3, "Delete Sample...");
    menu.addSeparator();
    menu.addItem (4, "Set sample to this beat and onward...");
    const auto options = juce::PopupMenu::Options().withParentComponent (owner.getParentComponent()).withTargetScreenArea (getScreenBounds().removeFromRight (getHeight()));
    menu.showMenuAsync (options, [view = juce::Component::SafePointer<EditBeatView> (&owner), row = row, id = sample->id, beat = owner.selection.front()] (int result)
                        {
        if (view == nullptr)
            return;

        switch (result)
        {
            case 1:
                if (const auto current = view->state.getSample (row); current && current->id == id && view->onEditSample)
                    view->onEditSample (row);
                break;
            case 2:
                view->showAddSamplesMenu (id);
                break;
            case 3:
                view->state.removeSample (row, id);
                break;
            case 4:
                view->state.assignSample (beat, row, true, id);
                view->updateSelection (view->selection);
                break;
            default:
                break;
        } });
}

void EditBeatView::showAddSamplesMenu (uint64_t replaceId)
{
    auto* parent = getParentComponent();
    if (selection.empty() || parent == nullptr)
        return;

    listboxMenu = std::make_unique<jux::ListBoxMenu>();
    listboxMenu->setRowHeight (50);
    listboxMenu->setMenuFromPopup (getAddSamplesMenu (selection.front(), replaceId));
    listboxMenu->setShouldCloseOnItemClick (true);
    listboxMenu->setOnRootBackToParent ([this]
                                        { listboxMenu->setVisible (false); });
    listboxMenu->setAlwaysOnTop (true);
    parent->addAndMakeVisible (*listboxMenu);
    listboxMenu->setBounds (parent->getLocalBounds());
}

juce::PopupMenu EditBeatView::getAddSamplesMenu (int beat, uint64_t replaceId)
{
    using namespace juce;
    PopupMenu menu;
    menu.addSectionHeader ("Factory Samples");
    const auto factorySamples = TickUtils::getFactorySamples();
    factorySamples->sortEntriesByFilename();
    for (auto i = 0; i < factorySamples->getNumEntries(); i++)
    {
        const auto& item = *factorySamples->getEntry (i);
        const auto sampleName = item.filename.upToLastOccurrenceOf (".", false, false);
        menu.addItem (sampleName, [this, sampleName, beat, replaceId]
                      {
            auto samples = TickUtils::getFactorySamples();
            if (const auto* entry = samples->getEntry (sampleName + ".wav"))
                state.importSample (sampleName, std::unique_ptr<InputStream> (samples->createStreamForEntry (*entry)), beat, replaceId); });
    }
    menu.addSeparator();
    menu.addItem ("Import Audio File...", TickUtils::canImport(), false, [this, beat, replaceId]
                  { fileChooser.launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                                             [this, beat, replaceId] (const FileChooser& chooser)
                                             {
#if JUCE_IOS || JUCE_ANDROID
                                                 if (const auto url = chooser.getURLResult(); ! url.isEmpty())
                                                     state.importSample (url, beat, replaceId);
#else
                                                 if (const auto file = chooser.getResult(); file.existsAsFile())
                                                     state.importSample (file, beat, replaceId);
#endif
                                             }); });
    return menu;
}

bool EditBeatView::SamplesModel::SampleOption::hitTest (int x, int /*y*/)
{
    if (owner.model.isLastRow (row))
        return false;
    // more options area...
    return x > getWidth() - getHeight() * 0.6;
}

inline bool EditBeatView::SamplesModel::isLastRow (int row) const
{
    return row < 0 || row >= owner.state.getSampleCount();
}

void EditBeatView::SamplesModel::listBoxItemClicked (int row, const juce::MouseEvent&)
{
    if (! isLastRow (row) && owner.selection.size() > 0)
    {
        owner.state.assignSample (owner.selection.front(), row);
        owner.updateSelection (owner.selection);
    }
    else if (row == owner.state.getSampleCount())
    {
        owner.updateSelection (owner.selection);
        owner.showAddSamplesMenu();
    }
}
