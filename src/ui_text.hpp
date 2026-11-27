#pragma once

#include <array>

namespace aster::ui {

struct Text {
    const wchar_t* english;
    const wchar_t* french;
};

inline constexpr std::array controls{
    Text{L"Brightness", L"Luminosité"},
    Text{L"Contrast", L"Contraste"},
};

inline constexpr Text languageLabel{L"Language", L"Langue"};
inline constexpr Text finding{L"Finding the monitor…", L"Recherche du moniteur…"};
inline constexpr Text reading{L"Reading monitor settings…", L"Lecture du moniteur…"};
inline constexpr Text refresh{L"&Refresh", L"&Relire"};
inline constexpr Text hdrLabel{L"Windows HDR", L"HDR Windows"};
inline constexpr Text enableHdr{L"Enable &HDR", L"Activer le &HDR"};
inline constexpr Text goSdr{L"Switch &to SDR", L"Passer en &SDR"};
inline constexpr Text blueLabel{L"Blue light filter", L"Lumière bleue réduite"};
inline constexpr Text enableFilter{L"&Enable filter", L"Activer le &filtre"};
inline constexpr Text disableFilter{L"Disable &filter", L"Désactiver le &filtre"};
inline constexpr Text restoreColors{L"Restore &colors", L"&Restaurer les couleurs"};
inline constexpr Text lastConfirmed{L"Last confirmed value  ", L"Dernière valeur confirmée  "};
inline constexpr Text localProfiles{L"Local profiles", L"Profils locaux"};
inline constexpr Text profileName{L"Profile name", L"Nom du profil"};
inline constexpr Text save{L"&Save", L"&Enregistrer"};
inline constexpr Text apply{L"&Apply", L"&Appliquer"};
inline constexpr Text pickProfile{L"Select a profile", L"Choisir un profil"};
inline constexpr Text displayAsleep{L"Display is asleep", L"Écran en veille"};
inline constexpr Text applying{L"Applying…", L"Application en cours…"};
inline constexpr Text writeRefused{L"Monitor rejected the command", L"Commande refusée par l’écran"};
inline constexpr Text differentValue{L"Monitor returned a different value", L"Valeur demandée non appliquée"};
inline constexpr Text unverified{L"Could not confirm the change", L"Écriture non confirmée"};
inline constexpr Text blocked{L"Request interrupted or unavailable", L"Demande interrompue ou indisponible"};
inline constexpr Text readError{L"Could not read the monitor", L"Lecture indisponible"};
inline constexpr Text ready{L"Connected · SDR", L"Connecté · SDR"};
inline constexpr Text notResponding{L"Connected · DDC/CI is not responding", L"Connecté · DDC/CI ne répond pas"};
inline constexpr Text disconnected{L"AG276QZD2 is disconnected or inactive", L"AG276QZD2 débranché ou inactif"};
inline constexpr Text hdrReadOnly{L"HDR active · settings are read-only", L"HDR actif · réglages en lecture seule"};
inline constexpr Text hdrSignalOff{L"HDR enabled · HDR signal inactive", L"HDR activé · signal HDR inactif"};
inline constexpr Text hdrUnknown{L"HDR state unknown · settings are read-only", L"État HDR inconnu · lecture seule"};
inline constexpr Text displayUnavailable{L"Display unavailable", L"Écran indisponible"};
inline constexpr Text ambiguous{L"Mirrored or ambiguous display", L"Écran dupliqué ou sélection ambiguë"};
inline constexpr Text switchingMode{L"Switching display mode…", L"Bascule en cours…"};
inline constexpr Text unavailable{L"Unavailable", L"Indisponible"};
inline constexpr Text hdrActive{L"HDR active", L"HDR actif"};
inline constexpr Text hdrEnabled{L"HDR enabled in Windows", L"HDR activé par Windows"};
inline constexpr Text switchingSdr{L"Switching to SDR…", L"Retour en SDR…"};
inline constexpr Text applyingColors{L"Applying color settings…", L"Réglage des couleurs en cours…"};
inline constexpr Text sdrOnly{L"Available in SDR", L"Disponible en SDR"};
inline constexpr Text filterOff{L"Off", L"Désactivé"};
inline constexpr Text filterOn{L"On · warmer image", L"Actif · image plus chaude"};
inline constexpr Text filterRestore{L"Previous colors can be restored", L"Restauration disponible"};
inline constexpr Text interruptedMode{L"Request interrupted. Refresh the display and try again.", L"Demande interrompue. Relisez l’écran, puis réessayez."};
inline constexpr Text hdrUnconfirmed{L"Could not confirm the HDR state", L"État HDR non confirmé"};
inline constexpr Text hdrRejected{L"Windows rejected the HDR change", L"Windows a refusé la bascule HDR"};
inline constexpr Text colorChangeError{L"Could not change the color settings", L"Le réglage des couleurs n’a pas abouti"};
inline constexpr Text filterReadError{L"Could not read the filter state", L"État du filtre indisponible"};
inline constexpr Text profileReplace{L"Replace the settings saved in this profile?", L"Remplacer les valeurs de ce profil ?"};
inline constexpr Text profileSaved{L"Profile saved · ", L"Profil enregistré · "};
inline constexpr Text profileSaveError{L"Could not save the local profile.", L"Impossible d’enregistrer le profil local."};
inline constexpr Text profileUnavailable{L"The profile settings are unavailable.", L"Réglages du profil indisponibles."};
inline constexpr Text profilePartial{L"Profile requested · some settings are unavailable.", L"Profil demandé · certains réglages sont indisponibles."};
inline constexpr Text profileRequested{L"Profile requested · ", L"Profil demandé · "};
inline constexpr Text profileLoadError{L"Could not read the local profiles file.", L"Impossible de lire le fichier de profils locaux."};
inline constexpr Text replace{L"Replace", L"Remplacer"};
inline constexpr Text cancel{L"Cancel", L"Annuler"};
inline constexpr Text saveLanguageError{L"Could not save the language preference", L"Impossible de mémoriser la langue"};

}
