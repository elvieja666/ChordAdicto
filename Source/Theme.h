#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"

// ---------------------------------------------------------------------------
//  Estilo visual (el mismo de Node): monocromo (negro, grises y blanco), lineas finas de 1 px,
//  esquinas rectas y letra mono (JetBrains Mono) con mayusculas chicas y espaciadas.
//  Lo prendido: blanco lleno con el texto en negro.
// ---------------------------------------------------------------------------
namespace Theme
{
    const juce::Colour window     { 0xff141414 };   // fondo de la ventana
    const juce::Colour well       { 0xff0b0b0b };   // secciones (recuadros hundidos)
    const juce::Colour pill       { 0xff1a1a1a };   // botones, menus, celdas
    const juce::Colour pillDown   { 0xff222222 };   // apretado
    const juce::Colour line       { 0xff3a3a3a };   // bordes finos
    const juce::Colour lineHover  { 0xff6a6a6a };   // borde con el mouse encima
    const juce::Colour track      { 0xff2e2e2e };   // lineas de fondo
    const juce::Colour ink        { 0xffc8c8c8 };   // texto
    const juce::Colour inkStrong  { 0xffececec };   // lo prendido (blanco)
    const juce::Colour inkDim     { 0xff6c6c6c };   // etiquetas chicas
    const juce::Colour inkFaint   { 0xff464646 };   // apagado
    const juce::Colour onInk      { 0xff141414 };   // texto sobre blanco

    inline juce::Typeface::Ptr typeface (int weight)
    {
        static juce::Typeface::Ptr light    = juce::Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoNLLight_ttf,    BinaryData::JetBrainsMonoNLLight_ttfSize);
        static juce::Typeface::Ptr regular  = juce::Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoNLRegular_ttf,  BinaryData::JetBrainsMonoNLRegular_ttfSize);
        static juce::Typeface::Ptr medium   = juce::Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoNLMedium_ttf,   BinaryData::JetBrainsMonoNLMedium_ttfSize);
        static juce::Typeface::Ptr semibold = juce::Typeface::createSystemTypefaceFor (BinaryData::JetBrainsMonoNLSemiBold_ttf, BinaryData::JetBrainsMonoNLSemiBold_ttfSize);
        switch (weight)
        {
            case 300: return light;
            case 500: return medium;
            case 600: return semibold;
            default:  return regular;
        }
    }

    inline juce::Font font (float height, int weight = 400, float kerning = 0.0f)
    {
        return juce::Font (juce::FontOptions (typeface (weight)).withHeight (height).withKerningFactor (kerning));
    }
    inline juce::Font buttonFont (float h = 10.5f) { return font (h, 500, 0.12f); }   // botones: mayusculas espaciadas
    inline juce::Font labelFont()                  { return font (10.0f, 400, 0.12f); } // etiquetas chicas
    inline juce::Font titleFont()                  { return font (11.0f, 500, 0.18f); } // ACORDES, VOICING, ARPEGIO
}
