namespace skp::ui
{

float editorScale (const juce::Component& c, float designWidth)
{
    const juce::Component* editor = c.findParentComponentOfClass<juce::AudioProcessorEditor>();
    if (editor == nullptr)
        editor = c.getTopLevelComponent();
    return editor != nullptr ? juce::jmax (0.5f, static_cast<float> (editor->getWidth()) / designWidth) : 1.0f;
}

} // namespace skp::ui
