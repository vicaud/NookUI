// Traductions de l'interface. Le texte français sert de clé : tr("Démarrer")
// renvoie la version dans la langue choisie dans les réglages.
#pragma once

int language_count();
const char* language_name(int index);   // nom de la langue dans cette langue
const char* tr(const char* french);
int system_language();                  // langue de Windows (pour le premier lancement)
