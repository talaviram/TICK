/*
  ==============================================================================

    UtilityFunctions.cpp
    Created: 3 Jan 2020 5:33:00pm
    Author:  Tal Aviram

  ==============================================================================
*/

#include "UtilityFunctions.h"
#include "components/LookAndFeel.h"
#include "model/MetronomeSettings.h"

const char* TickUtils::kPresetExtension = ".tickpreset";

File TickUtils::getUserFolder()
{
    return
#if JUCE_ANDROID
        File::getSpecialLocation (File::commonApplicationDataDirectory)
#elif ! JUCE_IOS
        File::getSpecialLocation (File::commonDocumentsDirectory).getChildFile (String (JucePlugin_Manufacturer)).getChildFile (String (JucePlugin_Name))
#else
        // hardcoded but ideally should be queried from single place.
        getAppGroupContainerLocation ("group.talaviram.TICKPresets")
#endif
            .getChildFile ("Presets");
}

static std::unique_ptr<Drawable> replaceColourAndReturnCopy (Drawable* baseImage, Colour newColour, Colour baseColour = Colours::black)
{
    auto colouredImage = baseImage->createCopy();
    colouredImage->replaceColour (baseColour, newColour);
    return colouredImage;
}

// TODO: REUSE THIS!!!
void TickUtils::setDrawableFromSVG (juce::DrawableButton* btn, juce::Drawable* baseImage)
{
    using namespace juce;
    std::unique_ptr<Drawable> normal = replaceColourAndReturnCopy (baseImage, Colours::white.darker());
    std::unique_ptr<Drawable> over = replaceColourAndReturnCopy (baseImage, Colours::white);
    std::unique_ptr<Drawable> down = replaceColourAndReturnCopy (baseImage, Colours::white.darker().darker());
    std::unique_ptr<Drawable> disabled = replaceColourAndReturnCopy (baseImage, Colours::darkgrey);
    std::unique_ptr<Drawable> normalOn = replaceColourAndReturnCopy (baseImage, TickLookAndFeel::Colours::secondaryColour);
    std::unique_ptr<Drawable> overOn = replaceColourAndReturnCopy (baseImage, TickLookAndFeel::Colours::secondaryColour.brighter());
    std::unique_ptr<Drawable> downOn = replaceColourAndReturnCopy (baseImage, TickLookAndFeel::Colours::secondaryColour.darker());
    btn->setImages (normal.get(), over.get(), down.get(), disabled.get(), normalOn.get(), overOn.get(), downOn.get());
}

bool TickUtils::isValidPreset (const juce::File& file)
{
    if (! file.existsAsFile())
        return false;

    ZipFile archive (file);
    return TickSettings::inspectArchive (archive).has_value();
}

void TickUtils::processClip (juce::AudioBuffer<float>& buf)
{
    for (auto ch = 0; ch < buf.getNumChannels(); ++ch)
        FloatVectorOperations::clip (buf.getWritePointer (ch), buf.getReadPointer (ch), -1.0f, 1.0f, buf.getNumSamples());
}

void TickUtils::fadeOut (juce::AudioBuffer<float>& buf)
{
    constexpr auto desiredLength = 20;
    const auto testLength = buf.getNumSamples() - desiredLength;
    const auto actualLength = testLength > 0 ? desiredLength : desiredLength - testLength;
    buf.applyGainRamp (buf.getNumSamples() - actualLength, actualLength, 1.0f, 0.0f);
}
