#include "PluginEditor.h"

SkTemplateEditor::SkTemplateEditor (SkTemplateProcessor& p)
    : AudioProcessorEditor (p),
      gainAttachment (p.parameters, "gain", gainSlider)
{
    setLookAndFeel (&lookAndFeel);

    gainSlider.setTextValueSuffix (" dB");
    addAndMakeVisible (gainSlider);

    gainLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (gainLabel);

    setSize (240, 280);
}

SkTemplateEditor::~SkTemplateEditor()
{
    setLookAndFeel (nullptr);
}

void SkTemplateEditor::paint (juce::Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));
}

void SkTemplateEditor::resized()
{
    auto area = getLocalBounds().reduced (20);
    gainLabel.setBounds (area.removeFromTop (24));
    gainSlider.setBounds (area);
}
