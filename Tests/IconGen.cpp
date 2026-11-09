// Gera os arquivos de ícone: Resources/icon.png (1024), Resources/icon.ico (16..256) e web/icon-*.png
#include <juce_gui_basics/juce_gui_basics.h>
#include "../Source/AppIcon.h"

static juce::MemoryBlock renderPng (int size)
{
    juce::Image img (juce::Image::ARGB, size, size, true);
    {
        juce::Graphics g (img);
        drawAuraMicIcon (g, (float) size);
    }
    juce::MemoryOutputStream out;
    juce::PNGImageFormat().writeImageToStream (img, out);
    return out.getMemoryBlock();
}

static bool writeIco (const juce::File& file, std::initializer_list<int> sizes)
{
    std::vector<juce::MemoryBlock> pngs;
    for (int s : sizes) pngs.push_back (renderPng (s));

    juce::MemoryOutputStream out;
    out.writeShort (0);                    // reservado
    out.writeShort (1);                    // tipo ícone
    out.writeShort ((short) pngs.size());

    int offset = 6 + 16 * (int) pngs.size();
    int i = 0;
    for (int s : sizes)
    {
        out.writeByte ((char) (s >= 256 ? 0 : s));
        out.writeByte ((char) (s >= 256 ? 0 : s));
        out.writeByte (0);                 // paleta
        out.writeByte (0);                 // reservado
        out.writeShort (1);                // planos
        out.writeShort (32);               // bits por pixel
        out.writeInt ((int) pngs[(size_t) i].getSize());
        out.writeInt (offset);
        offset += (int) pngs[(size_t) i].getSize();
        ++i;
    }
    for (auto& p : pngs) out.write (p.getData(), p.getSize());

    file.deleteFile();
    return file.replaceWithData (out.getData(), out.getDataSize());
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File root (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());

    auto res = root.getChildFile ("Resources");
    auto web = root.getChildFile ("web");
    res.createDirectory();
    web.createDirectory();

    bool ok = true;
    auto big = renderPng (1024);
    ok &= res.getChildFile ("icon.png").replaceWithData (big.getData(), big.getSize());
    ok &= writeIco (res.getChildFile ("icon.ico"), { 16, 24, 32, 48, 64, 128, 256 });
    for (int s : { 180, 192, 512 })
    {
        auto png = renderPng (s);
        ok &= web.getChildFile ("icon-" + juce::String (s) + ".png").replaceWithData (png.getData(), png.getSize());
    }

    std::printf ("%s\n", ok ? "icones gerados" : "falhou");
    return ok ? 0 : 1;
}
