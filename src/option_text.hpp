#pragma once

#include "monitor_options.hpp"
#include "ui_text.hpp"

namespace aster::ui {

struct Choice {
    DWORD value;
    Text caption;
};

inline constexpr std::array optionLabels{
    controls[0], controls[1], Text{L"Monitor volume", L"Volume du moniteur"},
    Text{L"Mute", L"Muet"}, Text{L"Video input", L"Entrée vidéo"},
    Text{L"Color gamut", L"Espace colorimétrique"}, Text{L"Refresh rate counter", L"Compteur de fréquence"},
    Text{L"Crosshair", L"Viseur"}, Text{L"USB charging", L"Charge USB"},
    Text{L"Intensity", L"Intensité"}, Text{L"Effect", L"Effet"}, Text{L"Color pattern", L"Motif de couleur"},
    Text{L"Red", L"Rouge"}, Text{L"Green", L"Vert"}, Text{L"Blue", L"Bleu"}
};
static_assert(optionLabels.size() == optionCount);

inline constexpr Text off{L"Off", L"Désactivé"};
inline constexpr Text on{L"On", L"Activé"};
inline constexpr std::array switched{Choice{0, off}, Choice{1, on}};
inline constexpr std::array muteChoices{Choice{2, off}, Choice{1, on}};
inline constexpr std::array inputs{
    Choice{0x0f, {L"DisplayPort 1", L"DisplayPort 1"}}, Choice{0x10, {L"DisplayPort 2", L"DisplayPort 2"}},
    Choice{0x11, {L"HDMI 1", L"HDMI 1"}}, Choice{0x12, {L"HDMI 2", L"HDMI 2"}}
};
inline constexpr std::array gamuts{
    Choice{0, {L"Panel native", L"Natif de la dalle"}}, Choice{2, {L"sRGB", L"sRGB"}},
    Choice{4, {L"DCI-P3", L"DCI-P3"}}
};
inline constexpr std::array corners{
    Choice{0, off}, Choice{1, {L"Top right", L"En haut à droite"}},
    Choice{2, {L"Bottom right", L"En bas à droite"}}, Choice{3, {L"Bottom left", L"En bas à gauche"}},
    Choice{4, {L"Top left", L"En haut à gauche"}}
};
inline constexpr std::array levels{
    Choice{0, off}, Choice{1, {L"Low", L"Faible"}}, Choice{2, {L"Medium", L"Moyenne"}},
    Choice{3, {L"High", L"Forte"}}
};
inline constexpr std::array effects{
    Choice{0, {L"Audio 1", L"Audio 1"}}, Choice{1, {L"Audio 2", L"Audio 2"}},
    Choice{2, {L"Static", L"Fixe"}}, Choice{3, {L"Dark point sweep", L"Balayage sombre"}},
    Choice{4, {L"Gradient shift", L"Dégradé animé"}}, Choice{5, {L"Spread fill", L"Remplissage progressif"}},
    Choice{6, {L"Drip fill", L"Gouttes"}}, Choice{7, {L"Spreading drip fill", L"Gouttes diffusées"}},
    Choice{8, {L"Breathing", L"Respiration"}}, Choice{9, {L"Light point sweep", L"Balayage lumineux"}},
    Choice{10, {L"Zoom", L"Zoom"}}, Choice{11, {L"Rainbow", L"Arc-en-ciel"}},
    Choice{12, {L"Wave", L"Vague"}}, Choice{13, {L"Flashing", L"Clignotement"}}, Choice{14, {L"Demo", L"Démo"}}
};
inline constexpr std::array patterns{
    Choice{0, {L"Red", L"Rouge"}}, Choice{1, {L"Green", L"Vert"}}, Choice{2, {L"Blue", L"Bleu"}},
    Choice{3, {L"Rainbow", L"Arc-en-ciel"}}, Choice{4, {L"Custom (monitor)", L"Personnalisé (moniteur)"}}
};

inline constexpr std::span<const Choice> optionChoices(size_t option) {
    switch (option) {
    case mute: return muteChoices;
    case input: return inputs;
    case gamut: return gamuts;
    case refreshCounter: return corners;
    case dialPoint: case usbCharge: return switched;
    case lightLevel: return levels;
    case lightEffect: return effects;
    case lightPattern: return patterns;
    default: return {};
    }
}

inline constexpr Text mainPage{L"Picture and profiles", L"Image et profils"};
inline constexpr Text displayPage{L"Monitor", L"Moniteur"};
inline constexpr Text lightPage{L"Rear lighting", L"Éclairage arrière"};
inline constexpr Text defaults{L"—", L"—"};
inline constexpr Text confirmInput{L"Change the monitor's video input?", L"Changer l’entrée vidéo du moniteur ?"};
inline constexpr Text inputHint{L"If the picture disappears, use the monitor's joystick to return to the previous input.",
    L"Si l’image disparaît, utilisez le joystick du moniteur pour revenir à l’entrée précédente."};
inline constexpr Text switchInput{L"Switch input", L"Changer d’entrée"};
inline constexpr Text restoreFilterFirst{L"Restore the blue light filter colors first", L"Restaurez d’abord les couleurs du filtre"};
inline constexpr Text selectNativeGamut{L"Select Panel native in Monitor", L"Choisissez Natif dans Moniteur"};
inline constexpr Text enableLightingFirst{L"Turn on the rear lighting first", L"Activez d’abord l’éclairage arrière"};
inline constexpr Text staticCustom{L"Choose Static and Custom to edit RGB", L"Choisissez Fixe et Personnalisé pour régler le RGB"};
inline constexpr Text windowsDisplay{L"Resolution and orientation in Windows", L"Résolution et orientation dans Windows"};

}
