// Gera um PNG da interface do plugin (para revisão visual sem abrir uma DAW).
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out (argc > 1 ? juce::String (argv[1]) : juce::String ("aura_ui.png"));

    AuraVocalProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
    editor->setVisible (true);

    auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
    out.deleteFile();
    juce::FileOutputStream stream (out);
    juce::PNGImageFormat png;
    const bool ok = png.writeImageToStream (image, stream);
    std::printf ("%s %s\n", ok ? "salvo" : "falhou", out.getFullPathName().toRawUTF8());

    editor.reset();
    return ok ? 0 : 1;
}
