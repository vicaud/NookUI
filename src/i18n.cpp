#include "i18n.h"
#include "app.h"

#include <cstring>
#include <string_view>
#include <unordered_map>

#if defined(_WIN32)
#include <windows.h>
#endif

namespace
{
// Ordre des langues : français, anglais, espagnol, allemand, italien, arabe.
constexpr const char* kLanguages[] = { "Fran\xC3\xA7" "ais", "English", "Espa\xC3\xB1ol", "Deutsch", "Italiano", "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9" };

struct Entry
{
    const char* fr;
    const char* other[5]; // en, es, de, it, ar
};

const Entry kEntries[] = {
    { "B\xC3\xAAta : demande les droits administrateur et modifie l'affichage de Windows (DWM).", { "Beta: needs administrator rights and modifies the Windows display (DWM).", "Beta: requiere derechos de administrador y modifica la pantalla de Windows (DWM).", "Beta: ben\xC3\xB6tigt Administratorrechte und ver\xC3\xA4ndert die Windows-Anzeige (DWM).", "Beta: richiede i diritti di amministratore e modifica la visualizzazione di Windows (DWM).", "\xD8\xAA\xD8\xAC\xD8\xB1\xD9\x8A\xD8\xA8\xD9\x8A: \xD9\x8A\xD8\xAA\xD8\xB7\xD9\x84\xD8\xA8 \xD8\xB5\xD9\x84\xD8\xA7\xD8\xAD\xD9\x8A\xD8\xA7\xD8\xAA \xD8\xA7\xD9\x84\xD9\x85\xD8\xB3\xD8\xA4\xD9\x88\xD9\x84 \xD9\x88\xD9\x8A\xD8\xB9\xD8\xAF\xD9\x91\xD9\x84 \xD8\xB9\xD8\xB1\xD8\xB6 \xD9\x88\xD9\x8A\xD9\x86\xD8\xAF\xD9\x88\xD8\xB2 (DWM)." } },
    { "B\xC3\xAAta : verre calcul\xC3\xA9 en direct, il demande plus de travail \xC3\xA0 la carte graphique.", { "Beta: the glass is rendered live, so it asks more of the graphics card.", "Beta: el cristal se calcula en directo y exige m\xC3\xA1s a la tarjeta gr\xC3\xA1" "fica.", "Beta: Das Glas wird live berechnet und fordert die Grafikkarte st\xC3\xA4rker.", "Beta: il vetro \xC3\xA8 calcolato in diretta e impegna di pi\xC3\xB9 la scheda grafica.", "\xD8\xAA\xD8\xAC\xD8\xB1\xD9\x8A\xD8\xA8\xD9\x8A: \xD9\x8A\xD9\x8F\xD8\xAD\xD8\xB3\xD8\xA8 \xD8\xA7\xD9\x84\xD8\xB2\xD8\xAC\xD8\xA7\xD8\xAC \xD9\x85\xD8\xA8\xD8\xA7\xD8\xB4\xD8\xB1\xD8\xA9 \xD9\x88\xD9\x8A\xD8\xAA\xD8\xB7\xD9\x84\xD8\xA8 \xD8\xAC\xD9\x87\xD8\xAF\xD9\x8B\xD8\xA7 \xD8\xA3\xD9\x83\xD8\xA8\xD8\xB1 \xD9\x85\xD9\x86 \xD8\xA8\xD8\xB7\xD8\xA7\xD9\x82\xD8\xA9 \xD8\xA7\xD9\x84\xD8\xB1\xD8\xB3\xD9\x88\xD9\x85\xD9\x8A\xD8\xA7\xD8\xAA." } },
    { "Sous Wayland, il d\xC3\xA9" "forme le fond d'\xC3\xA9" "cran : les fen\xC3\xAAtres n'y apparaissent pas.", { "On Wayland it refracts the wallpaper: windows don't show through it.", "En Wayland deforma el fondo de pantalla: las ventanas no se ven a trav\xC3\xA9s.", "Unter Wayland bricht es das Hintergrundbild: Fenster sind nicht zu sehen.", "Su Wayland deforma lo sfondo: le finestre non si vedono attraverso.", "\xD8\xB9\xD9\x84\xD9\x89 Wayland \xD9\x8A\xD8\xB4\xD9\x88\xD9\x91\xD9\x87 \xD8\xAE\xD9\x84\xD9\x81\xD9\x8A\xD8\xA9 \xD8\xA7\xD9\x84\xD8\xB4\xD8\xA7\xD8\xB4\xD8\xA9 \xD9\x81\xD9\x82\xD8\xB7: \xD9\x84\xD8\xA7 \xD8\xAA\xD8\xB8\xD9\x87\xD8\xB1 \xD8\xA7\xD9\x84\xD9\x86\xD9\x88\xD8\xA7\xD9\x81\xD8\xB0 \xD9\x85\xD9\x86 \xD8\xAE\xD9\x84\xD8\xA7\xD9\x84\xD9\x87." } },
    { "Peut g\xC3\xAAner certains anti-triche de jeux ou cesser apr\xC3\xA8s une mise \xC3\xA0 jour de Windows.", { "May upset some game anti-cheats or stop after a Windows update.", "Puede molestar a algunos antitrampas o dejar de funcionar tras una actualizaci\xC3\xB3n.", "Kann Anti-Cheat-Systeme st\xC3\xB6ren oder nach einem Windows-Update ausfallen.", "Pu\xC3\xB2 disturbare alcuni anti-cheat o smettere dopo un aggiornamento di Windows.", "\xD9\x82\xD8\xAF \xD9\x8A\xD8\xAA\xD8\xB9\xD8\xA7\xD8\xB1\xD8\xB6 \xD9\x85\xD8\xB9 \xD8\xA8\xD8\xB9\xD8\xB6 \xD8\xA3\xD9\x86\xD8\xB8\xD9\x85\xD8\xA9 \xD9\x85\xD9\x83\xD8\xA7\xD9\x81\xD8\xAD\xD8\xA9 \xD8\xA7\xD9\x84\xD8\xBA\xD8\xB4 \xD8\xA3\xD9\x88 \xD9\x8A\xD8\xAA\xD9\x88\xD9\x82\xD9\x81 \xD8\xA8\xD8\xB9\xD8\xAF \xD8\xAA\xD8\xAD\xD8\xAF\xD9\x8A\xD8\xAB \xD9\x88\xD9\x8A\xD9\x86\xD8\xAF\xD9\x88\xD8\xB2." } },
    { "En cas de probl\xC3\xA8me, repasse simplement sur Acrylic / Blur.", { "If anything goes wrong, just switch back to Acrylic / Blur.", "Si hay problemas, vuelve a Acrylic / Blur.", "Bei Problemen einfach zur\xC3\xBC" "ck zu Acrylic / Blur.", "In caso di problemi, torna ad Acrylic / Blur.", "\xD8\xB9\xD9\x86\xD8\xAF \xD8\xAD\xD8\xAF\xD9\x88\xD8\xAB \xD9\x85\xD8\xB4\xD9\x83\xD9\x84\xD8\xA9\xD8\x8C \xD8\xB9\xD8\xAF \xD8\xA5\xD9\x84\xD9\x89 Acrylic / Blur." } },
    { "Propuls\xC3\xA9 par Vibrance \xE2\x80\x94 moteur vibranceUI de 59xa et de l'\xC3\xA9quipe project-vibrance", { "Powered by Vibrance \xE2\x80\x94 vibranceUI engine by 59xa and the project-vibrance team", "Impulsado por Vibrance \xE2\x80\x94 motor vibranceUI de 59xa y el equipo project-vibrance", "Basiert auf Vibrance \xE2\x80\x94 vibranceUI-Engine von 59xa und dem project-vibrance-Team", "Basato su Vibrance \xE2\x80\x94 motore vibranceUI di 59xa e del team project-vibrance", "\xD9\x85\xD8\xAF\xD8\xB9\xD9\x88\xD9\x85 \xD8\xA8\xD9\x80 Vibrance \xE2\x80\x94 \xD9\x85\xD8\xAD\xD8\xB1\xD9\x83 vibranceUI \xD9\x85\xD9\x86 59xa \xD9\x88\xD9\x81\xD8\xB1\xD9\x8A\xD9\x82 project-vibrance" } },
    { "Liquid (b\xC3\xAAta)", { "Liquid (beta)", "Liquid (beta)", "Liquid (Beta)", "Liquid (beta)", "Liquid (\xD8\xAA\xD8\xAC\xD8\xB1\xD9\x8A\xD8\xA8\xD9\x8A)" } },
    { "Adapter \xC3\xA0 l'\xC3\xA9" "cran", { "Fit to screen", "Ajustar a la pantalla", "An Bildschirm anpassen", "Adatta allo schermo" , "\xD9\x85\xD9\x84\xD8\xA7\xD8\xA1\xD9\x85\xD8\xA9 \xD8\xA7\xD9\x84\xD8\xB4\xD8\xA7\xD8\xB4\xD8\xA9" } },
    { "r\xC3\xA9" "duit sur les petits \xC3\xA9" "crans", { "smaller on small screens", "m\xC3\xA1s peque\xC3\xB1" "a en pantallas peque\xC3\xB1" "as", "kleiner auf kleinen Bildschirmen", "pi\xC3\xB9 piccola su schermi piccoli" , "\xD8\xA3\xD8\xB5\xD8\xBA\xD8\xB1 \xD8\xB9\xD9\x84\xD9\x89 \xD8\xA7\xD9\x84\xD8\xB4\xD8\xA7\xD8\xB4\xD8\xA7\xD8\xAA \xD8\xA7\xD9\x84\xD8\xB5\xD8\xBA\xD9\x8A\xD8\xB1\xD8\xA9" } },
    { "\xC3\x8Ele ouverte", { "Open island", "Isla abierta", "Ge\xC3\xB6" "ffnete Insel", "Isola aperta" , "\xD8\xA7\xD9\x84\xD8\xAC\xD8\xB2\xD9\x8A\xD8\xB1\xD8\xA9 \xD8\xA7\xD9\x84\xD9\x85\xD9\x81\xD8\xAA\xD9\x88\xD8\xAD\xD8\xA9" } },
    { "Effets sonores", { "Sound effects", "Efectos de sonido", "Soundeffekte", "Effetti sonori" , "\xD8\xA7\xD9\x84\xD9\x85\xD8\xA4\xD8\xAB\xD8\xB1\xD8\xA7\xD8\xAA \xD8\xA7\xD9\x84\xD8\xB5\xD9\x88\xD8\xAA\xD9\x8A\xD8\xA9" } },
    { "Activ\xC3\xA9", { "On", "Activado", "An", "Attivo" , "\xD9\x85\xD9\x81\xD8\xB9\xD9\x91\xD9\x84" } },
    { "Alertes", { "Alerts", "Alertas", "Hinweise", "Avvisi", "\xD8\xA7\xD9\x84\xD8\xAA\xD9\x86\xD8\xA8\xD9\x8A\xD9\x87\xD8\xA7\xD8\xAA" } },
    { "Notifications activ\xC3\xA9" "es", { "Notifications on", "Notificaciones activadas", "Mitteilungen an", "Notifiche attive", "\xD8\xA7\xD9\x84\xD8\xA5\xD8\xB4\xD8\xB9\xD8\xA7\xD8\xB1\xD8\xA7\xD8\xAA \xD9\x85\xD9\x81\xD8\xB9\xD9\x91\xD9\x84\xD8\xA9" } },
    { "Notifications d\xC3\xA9sactiv\xC3\xA9" "es", { "Notifications off", "Notificaciones desactivadas", "Mitteilungen aus", "Notifiche disattivate", "\xD8\xA7\xD9\x84\xD8\xA5\xD8\xB4\xD8\xB9\xD8\xA7\xD8\xB1\xD8\xA7\xD8\xAA \xD9\x85\xD8\xB9\xD8\xB7\xD9\x91\xD9\x84\xD8\xA9" } },
    { "Notifications", { "Notifications", "Notificaciones", "Mitteilungen", "Notifiche", "\xD8\xA7\xD9\x84\xD8\xA5\xD8\xB4\xD8\xB9\xD8\xA7\xD8\xB1\xD8\xA7\xD8\xAA" } },
    { "Charge et batterie", { "Charging and battery", "Carga y bater\xC3\xAD" "a", "Laden und Akku", "Ricarica e batteria", "\xD8\xA7\xD9\x84\xD8\xB4\xD8\xAD\xD9\x86 \xD9\x88\xD8\xA7\xD9\x84\xD8\xA8\xD8\xB7\xD8\xA7\xD8\xB1\xD9\x8A\xD8\xA9" } },
    { "Volume et luminosit\xC3\xA9", { "Volume and brightness", "Volumen y brillo", "Lautst\xC3\xA4rke und Helligkeit", "Volume e luminosit\xC3\xA0", "\xD8\xA7\xD9\x84\xD8\xB5\xD9\x88\xD8\xAA \xD9\x88\xD8\xA7\xD9\x84\xD8\xB3\xD8\xB7\xD9\x88\xD8\xB9" } },
    { "Aper\xC3\xA7u du copier", { "Copy preview", "Vista previa al copiar", "Kopiervorschau", "Anteprima copia", "\xD9\x85\xD8\xB9\xD8\xA7\xD9\x8A\xD9\x86\xD8\xA9 \xD8\xA7\xD9\x84\xD9\x86\xD8\xB3\xD8\xAE" } },
    { "Ne pas d\xC3\xA9ranger", { "Do not disturb", "No molestar", "Nicht st\xC3\xB6ren", "Non disturbare", "\xD8\xB9\xD8\xAF\xD9\x85 \xD8\xA7\xD9\x84\xD8\xA5\xD8\xB2\xD8\xB9\xD8\xA7\xD8\xAC" } },
    { "en plein \xC3\xA9" "cran", { "in full screen", "en pantalla completa", "im Vollbild", "a schermo intero", "\xD9\x81\xD9\x8A \xD9\x85\xD9\x84\xD8\xA1 \xD8\xA7\xD9\x84\xD8\xB4\xD8\xA7\xD8\xB4\xD8\xA9" } },
    { "Veille automatique", { "Automatic standby", "Reposo autom\xC3\xA1tico", "Automatischer Standby", "Standby automatico", "\xD8\xA7\xD8\xB3\xD8\xAA\xD8\xB9\xD8\xAF\xD8\xA7\xD8\xAF \xD8\xAA\xD9\x84\xD9\x82\xD8\xA7\xD8\xA6\xD9\x8A" } },
    { "branch\xC3\xA9 et inactif", { "plugged in and idle", "enchufado e inactivo", "angeschlossen und inaktiv", "collegato e inattivo", "\xD9\x85\xD9\x88\xD8\xB5\xD9\x88\xD9\x84 \xD9\x88\xD8\xAE\xD8\xA7\xD9\x85\xD9\x84" } },
    { "Apr\xC3\xA8s", { "After", "Despu\xC3\xA9s de", "Nach", "Dopo", "\xD8\xA8\xD8\xB9\xD8\xAF" } },
    { "maintenant", { "now", "ahora", "jetzt", "ora", "\xD8\xA7\xD9\x84\xD8\xA2\xD9\x86" } },
    { "En charge", { "Charging", "Cargando", "L\xC3\xA4" "dt", "In carica", "\xD9\x82\xD9\x8A\xD8\xAF \xD8\xA7\xD9\x84\xD8\xB4\xD8\xAD\xD9\x86" } },
    { "Batterie faible", { "Low battery", "Bater\xC3\xAD" "a baja", "Akku schwach", "Batteria scarica", "\xD8\xA7\xD9\x84\xD8\xA8\xD8\xB7\xD8\xA7\xD8\xB1\xD9\x8A\xD8\xA9 \xD9\x85\xD9\x86\xD8\xAE\xD9\x81\xD8\xB6\xD8\xA9" } },
    { "Copi\xC3\xA9", { "Copied", "Copiado", "Kopiert", "Copiato", "\xD8\xAA\xD9\x85 \xD8\xA7\xD9\x84\xD9\x86\xD8\xB3\xD8\xAE" } },
    { "Image", { "Image", "Imagen", "Bild", "Immagine", "\xD8\xB5\xD9\x88\xD8\xB1\xD8\xA9" } },
    { "L\xC3\xA2" "che pour d\xC3\xA9poser", { "Drop to keep", "Suelta para guardar", "Loslassen zum Ablegen", "Rilascia per tenere", "\xD8\xA3\xD9\x81\xD9\x84\xD8\xAA \xD9\x84\xD9\x84\xD8\xAD\xD9\x81\xD8\xB8" } },
    { "Glisse des fichiers ici pour les garder sous la main", { "Drag files here to keep them at hand", "Arrastra archivos aqu\xC3\xAD para tenerlos a mano", "Dateien hierher ziehen, um sie griffbereit zu haben", "Trascina qui i file per tenerli a portata di mano", "\xD8\xA7\xD8\xB3\xD8\xAD\xD8\xA8 \xD8\xA7\xD9\x84\xD9\x85\xD9\x84\xD9\x81\xD8\xA7\xD8\xAA \xD9\x87\xD9\x86\xD8\xA7 \xD9\x84\xD8\xAA\xD8\xA8\xD9\x82\xD9\x89 \xD9\x81\xD9\x8A \xD9\x85\xD8\xAA\xD9\x86\xD8\xA7\xD9\x88\xD9\x84\xD9\x83" } },
    { "Tout retirer", { "Remove all", "Quitar todo", "Alle entfernen", "Rimuovi tutto", "\xD8\xA5\xD8\xB2\xD8\xA7\xD9\x84\xD8\xA9 \xD8\xA7\xD9\x84\xD9\x83\xD9\x84" } },
    { "Auj.", { "Today", "Hoy", "Heute", "Oggi", "\xD8\xA7\xD9\x84\xD9\x8A\xD9\x88\xD9\x85" } },
    { "Demain", { "Tomorrow", "Ma\xC3\xB1" "ana", "Morgen", "Domani", "\xD8\xBA\xD8\xAF\xD8\xA7\xD9\x8B" } },
    { "Dans", { "In", "En", "In", "Tra", "\xD8\xAE\xD9\x84\xD8\xA7\xD9\x84" } },
    { "j", { "d", "d", "T.", "g", "\xD9\x8A\xD9\x88\xD9\x85" } },
    { "Vent", { "Wind", "Viento", "Wind", "Vento", "\xD8\xA7\xD9\x84\xD8\xB1\xD9\x8A\xD8\xA7\xD8\xAD" } },
    { "Humidit\xC3\xA9", { "Humidity", "Humedad", "Feuchte", "Umidit\xC3\xA0", "\xD8\xA7\xD9\x84\xD8\xB1\xD8\xB7\xD9\x88\xD8\xA8\xD8\xA9" } },
    { "IQA", { "AQI", "ICA", "LQI", "IQA", "\xD8\xAC\xD9\x88\xD8\xAF\xD8\xA9 \xD8\xA7\xD9\x84\xD9\x87\xD9\x88\xD8\xA7\xD8\xA1" } },
    { "Widgets", { "Widgets", "Widgets", "Widgets", "Widget", "\xD8\xA7\xD9\x84\xD8\xA3\xD8\xAF\xD9\x88\xD8\xA7\xD8\xAA" } },
    { "molette ou points pour en changer", { "scroll or dots to switch", "rueda o puntos para cambiar", "Mausrad oder Punkte zum Wechseln", "rotellina o punti per cambiare", "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xAC\xD9\x84\xD8\xA9 \xD8\xA3\xD9\x88 \xD8\xA7\xD9\x84\xD9\x86\xD9\x82\xD8\xA7\xD8\xB7 \xD9\x84\xD9\x84\xD8\xAA\xD8\xA8\xD8\xAF\xD9\x8A\xD9\x84" } },
    { "Appareil connect\xC3\xA9", { "Device connected", "Dispositivo conectado", "Ger\xC3\xA4t verbunden", "Dispositivo connesso" , "\xD8\xAA\xD9\x85 \xD8\xA7\xD9\x84\xD8\xA7\xD8\xAA\xD8\xB5\xD8\xA7\xD9\x84" } },
    { "Date", { "Date", "Fecha", "Datum", "Data", "\xD8\xA7\xD9\x84\xD8\xAA\xD8\xA7\xD8\xB1\xD9\x8A\xD8\xAE" } },
    { "M\xC3\xA9t\xC3\xA9o", { "Weather", "Tiempo", "Wetter", "Meteo", "\xD8\xA7\xD9\x84\xD8\xB7\xD9\x82\xD8\xB3" } },
    { "Ensoleill\xC3\xA9", { "Sunny", "Soleado", "Sonnig", "Soleggiato", "\xD9\x85\xD8\xB4\xD9\x85\xD8\xB3" } },
    { "Peu nuageux", { "Partly cloudy", "Poco nuboso", "Leicht bew\xC3\xB6lkt", "Poco nuvoloso", "\xD8\xBA\xD8\xA7\xD8\xA6\xD9\x85 \xD8\xAC\xD8\xB2\xD8\xA6\xD9\x8A\xD8\xA7\xD9\x8B" } },
    { "Nuageux", { "Cloudy", "Nublado", "Bew\xC3\xB6lkt", "Nuvoloso", "\xD8\xBA\xD8\xA7\xD8\xA6\xD9\x85" } },
    { "Brouillard", { "Fog", "Niebla", "Nebel", "Nebbia", "\xD8\xB6\xD8\xA8\xD8\xA7\xD8\xA8" } },
    { "Bruine", { "Drizzle", "Llovizna", "Nieselregen", "Pioviggine", "\xD8\xB1\xD8\xB0\xD8\xA7\xD8\xB0" } },
    { "Pluie", { "Rain", "Lluvia", "Regen", "Pioggia", "\xD9\x85\xD8\xB7\xD8\xB1" } },
    { "Neige", { "Snow", "Nieve", "Schnee", "Neve", "\xD8\xAB\xD9\x84\xD8\xAC" } },
    { "Orage", { "Thunderstorm", "Tormenta", "Gewitter", "Temporale", "\xD8\xB9\xD8\xA7\xD8\xB5\xD9\x81\xD8\xA9 \xD8\xB1\xD8\xB9\xD8\xAF\xD9\x8A\xD8\xA9" } },
    { "Max.", { "H:", "M\xC3\xA1x.", "H:", "Max", "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB8\xD9\x85\xD9\x89" } },
    { "Min.", { "L:", "M\xC3\xADn.", "T:", "Min", "\xD8\xA7\xD9\x84\xD8\xB5\xD8\xBA\xD8\xB1\xD9\x89" } },
    { "Ma position", { "My location", "Mi ubicaci\xC3\xB3n", "Mein Standort", "La mia posizione", "\xD9\x85\xD9\x88\xD9\x82\xD8\xB9\xD9\x8A" } },
    { "Recherche de la m\xC3\xA9t\xC3\xA9o\xE2\x80\xA6", { "Getting the weather\xE2\x80\xA6", "Buscando el tiempo\xE2\x80\xA6", "Wetter wird geladen\xE2\x80\xA6", "Ricerca meteo\xE2\x80\xA6", "\xD8\xAC\xD8\xA7\xD8\xB1\xD9\x8D \xD8\xAC\xD9\x84\xD8\xA8 \xD8\xA7\xD9\x84\xD8\xB7\xD9\x82\xD8\xB3\xE2\x80\xA6" } },
    { "M\xC3\xA9t\xC3\xA9o indisponible", { "Weather unavailable", "Tiempo no disponible", "Wetter nicht verf\xC3\xBCgbar", "Meteo non disponibile", "\xD8\xA7\xD9\x84\xD8\xB7\xD9\x82\xD8\xB3 \xD8\xBA\xD9\x8A\xD8\xB1 \xD9\x85\xD8\xAA\xD8\xA7\xD8\xAD" } },
    { "Pile de gauche", { "Left stack", "Pila izquierda", "Linker Stapel", "Pila sinistra", "\xD8\xA7\xD9\x84\xD9\x85\xD8\xAC\xD9\x85\xD9\x88\xD8\xB9\xD8\xA9 \xD8\xA7\xD9\x84\xD9\x8A\xD8\xB3\xD8\xB1\xD9\x89" } },
    { "Pile de droite", { "Right stack", "Pila derecha", "Rechter Stapel", "Pila destra", "\xD8\xA7\xD9\x84\xD9\x85\xD8\xAC\xD9\x85\xD9\x88\xD8\xB9\xD8\xA9 \xD8\xA7\xD9\x84\xD9\x8A\xD9\x85\xD9\x86\xD9\x89" } },
    { "Molette pour passer d'un widget \xC3\xA0 l'autre", { "Scroll to switch widgets", "Rueda para cambiar de widget", "Mausrad zum Wechseln", "Rotellina per cambiare widget", "\xD8\xA7\xD8\xB3\xD8\xAA\xD8\xAE\xD8\xAF\xD9\x85 \xD8\xA7\xD9\x84\xD8\xB9\xD8\xAC\xD9\x84\xD8\xA9 \xD9\x84\xD9\x84\xD8\xAA\xD9\x86\xD9\x82\xD9\x84" } },
    { "Piles de widgets", { "Widget stacks", "Pilas de widgets", "Widget-Stapel", "Pile di widget", "\xD9\x85\xD8\xAC\xD9\x85\xD9\x88\xD8\xB9\xD8\xA7\xD8\xAA \xD8\xA7\xD9\x84\xD8\xA3\xD8\xAF\xD9\x88\xD8\xA7\xD8\xAA" } },
    { "clic droit ou appui long sur un widget", { "right-click or long-press a widget", "clic derecho o mantener pulsado", "Rechtsklick oder lange dr\xC3\xBC" "cken", "clic destro o pressione lunga", "\xD9\x86\xD9\x82\xD8\xB1 \xD8\xA8\xD8\xB2\xD8\xB1 \xD8\xA7\xD9\x84\xD9\x81\xD8\xA3\xD8\xB1\xD8\xA9 \xD8\xA7\xD9\x84\xD8\xA3\xD9\x8A\xD9\x85\xD9\x86 \xD8\xA3\xD9\x88 \xD8\xB6\xD8\xBA\xD8\xB7 \xD9\x85\xD8\xB7\xD9\x88\xD9\x91\xD9\x84" } },
    { "Dur\xC3\xA9" "e", { "Duration", "Duraci\xC3\xB3n", "Dauer", "Durata", "\xD8\xA7\xD9\x84\xD9\x85\xD8\xAF\xD8\xA9" } },
    { "R\xC3\xA9init.", { "Reset", "Reiniciar", "Zur\xC3\xBC" "cks.", "Azzera", "\xD8\xA5\xD8\xB9\xD8\xA7\xD8\xAF\xD8\xA9" } },
    { "Arr\xC3\xAAter", { "Stop", "Detener", "Stopp", "Ferma", "\xD8\xA5\xD9\x8A\xD9\x82\xD8\xA7\xD9\x81" } },
    { "Gauche", { "Left", "Izquierda", "Links", "Sinistra" , "اليسار" } },
    { "Droite", { "Right", "Derecha", "Rechts", "Destra" , "اليمين" } },
    { "Affichage", { "Display", "Pantalla", "Anzeige", "Visualizzazione" , "العرض" } },
    { "Position et taille", { "Position and size", "Posición y tamaño", "Position und Größe", "Posizione e dimensione" , "الموضع والحجم" } },
    { "Classique", { "Classic", "Clásico", "Klassisch", "Classica" , "كلاسيكي" } },
    { "Compact", { "Compact", "Compacto", "Kompakt", "Compatta" , "مضغوط" } },
    { "Veille", { "StandBy", "Reposo", "Standby", "Standby" , "وضع الاستعداد" } },
    { "Dock", { "Dock", "Dock", "Dock", "Dock" , "Dock" } },
    { "dock", { "dock", "dock", "Dock", "dock" , "dock" } },
    { "Mode", { "Mode", "Modo", "Modus", "Modalità" , "الوضع" } },
    { "Coller en haut", { "Stick to top", "Pegar arriba", "Oben andocken", "Attacca in alto" , "الالتصاق بالأعلى" } },
    { "Widget de gauche", { "Left widget", "Widget izquierdo", "Linkes Widget", "Widget sinistro" , "الأداة اليسرى" } },
    { "Widget de droite", { "Right widget", "Widget derecho", "Rechtes Widget", "Widget destro" , "الأداة اليمنى" } },
    { "Horloge", { "Clock", "Reloj", "Uhr", "Orologio" , "الساعة" } },
    { "Taille", { "Size", "Tamaño", "Größe", "Dimensione" , "الحجم" } },
    { "Largeur", { "Width", "Ancho", "Breite", "Larghezza" , "العرض" } },
    { "Hauteur", { "Height", "Alto", "Höhe", "Altezza" , "الارتفاع" } },
    { "Position horizontale", { "Horizontal position", "Posición horizontal", "Horizontale Position", "Posizione orizzontale" , "الموضع الأفقي" } },
    { "Écart avec le haut", { "Gap from top", "Distancia superior", "Abstand oben", "Distanza dall'alto" , "المسافة من الأعلى" } },
    { "Par défaut", { "Default", "Por defecto", "Standard", "Predefinito" , "افتراضي" } },
    { "Annuler", { "Cancel", "Cancelar", "Abbrechen", "Annulla" , "إلغاء" } },
    { "Ouvrir l'îlot", { "Open the island", "Abrir la isla", "Insel öffnen", "Apri l'isola" , "افتح الجزيرة" } },
    { "Quitter", { "Quit", "Salir", "Beenden", "Esci" , "إنهاء" } },
    { "Aucune musique en cours", { "Nothing playing", "No se reproduce nada", "Keine Wiedergabe", "Nessuna riproduzione" , "لا شيء قيد التشغيل" } },
    { "Lecteur indisponible", { "Player unavailable", "Reproductor no disponible", "Player nicht verfügbar", "Lettore non disponibile" , "المشغّل غير متاح" } },
    { "Lance une musique (Spotify, YouTube...)", { "Play some music (Spotify, YouTube...)", "Pon música (Spotify, YouTube...)", "Starte Musik (Spotify, YouTube...)", "Avvia della musica (Spotify, YouTube...)" , "شغّل موسيقى (Spotify، YouTube...)" } },
    { "Il manque le fichier vibrance_win32_interop.dll", { "The file vibrance_win32_interop.dll is missing", "Falta el archivo vibrance_win32_interop.dll", "Die Datei vibrance_win32_interop.dll fehlt", "Manca il file vibrance_win32_interop.dll" , "الملف vibrance_win32_interop.dll مفقود" } },
    { "Tour", { "Lap", "Vuelta", "Runde", "Giro" , "لفة" } },
    { "Pause", { "Pause", "Pausa", "Pause", "Pausa" , "إيقاف مؤقت" } },
    { "Reprendre", { "Resume", "Reanudar", "Weiter", "Riprendi" , "استئناف" } },
    { "Démarrer", { "Start", "Iniciar", "Starten", "Avvia" , "ابدأ" } },
    { "Réinitialiser", { "Reset", "Reiniciar", "Zurücksetzen", "Azzera" , "إعادة تعيين" } },
    { "Terminé", { "Done", "Terminado", "Fertig", "Finito" , "انتهى" } },
    { "En pause", { "Paused", "En pausa", "Pausiert", "In pausa" , "متوقف مؤقتًا" } },
    { "Minuteur", { "Timer", "Temporizador", "Timer", "Timer" , "المؤقت" } },
    { "Chrono", { "Stopwatch", "Cronómetro", "Stoppuhr", "Cronometro" , "ساعة الإيقاف" } },
    { "Réglages", { "Settings", "Ajustes", "Einstellungen", "Impostazioni" , "الإعدادات" } },
    { "Langue", { "Language", "Idioma", "Sprache", "Lingua" , "اللغة" } },
    { "Couleur d'accent", { "Accent colour", "Color de acento", "Akzentfarbe", "Colore d'accento" , "لون التمييز" } },
    { "Son de fin", { "End sound", "Sonido final", "Endton", "Suono finale" , "صوت الانتهاء" } },
    { "Favoris", { "Favourites", "Favoritos", "Favoriten", "Preferiti" , "المفضلة" } },
    { "Orange", { "Orange", "Naranja", "Orange", "Arancione" , "برتقالي" } },
    { "Bleu", { "Blue", "Azul", "Blau", "Blu" , "أزرق" } },
    { "Vert", { "Green", "Verde", "Grün", "Verde" , "أخضر" } },
    { "Rose", { "Pink", "Rosa", "Pink", "Rosa" , "وردي" } },
    { "Violet", { "Purple", "Violeta", "Violett", "Viola" , "بنفسجي" } },
    { "Jaune", { "Yellow", "Amarillo", "Gelb", "Giallo" , "أصفر" } },
    { "Apparence", { "Appearance", "Apariencia", "Darstellung", "Aspetto" , "المظهر" } },
    { "Clair", { "Light", "Claro", "Hell", "Chiaro" , "فاتح" } },
    { "Sombre", { "Dark", "Oscuro", "Dunkel", "Scuro" , "داكن" } },
    { "Comportement", { "Behaviour", "Comportamiento", "Verhalten", "Comportamento" , "السلوك" } },
    { "Ouverture au survol", { "Opens on hover", "Se abre al pasar", "Öffnet beim Überfahren", "Si apre al passaggio" , "يفتح عند التمرير" } },
    { "Ouverture au clic", { "Opens on click", "Se abre con clic", "Öffnet per Klick", "Si apre al clic" , "يفتح بالنقر" } },
    { "Son : ", { "Sound: ", "Sonido: ", "Ton: ", "Suono: " , "الصوت: " } },
    { "Lecteur", { "Player", "Reproductor", "Player", "Lettore" , "المشغّل" } },
    { "Visualiseur affiché", { "Visualiser on", "Visualizador activado", "Visualizer an", "Visualizzatore attivo" , "المؤثر الصوتي ظاهر" } },
    { "Visualiseur masqué", { "Visualiser off", "Visualizador oculto", "Visualizer aus", "Visualizzatore nascosto" , "المؤثر الصوتي مخفي" } },
    { "Thème", { "Theme", "Tema", "Design", "Tema" , "السمة" } },
    { "Fond", { "Background", "Fondo", "Hintergrund", "Sfondo" , "الخلفية" } },
    { "Solide", { "Solid", "Sólido", "Deckend", "Solido" , "صلبة" } },
    { "Transparence", { "Transparency", "Transparencia", "Transparenz", "Trasparenza" , "الشفافية" } },
    { "Taille de la pilule", { "Pill size", "Tamaño de la píldora", "Pillengröße", "Dimensione pillola" , "حجم الكبسولة" } },
    { "Ombre", { "Shadow", "Sombra", "Schatten", "Ombra" , "الظل" } },
    { "Lancer au démarrage", { "Launch at startup", "Abrir al iniciar", "Beim Start öffnen", "Avvia all'accesso" , "التشغيل عند بدء التشغيل" } },
    { "avec Windows", { "with Windows", "con Windows", "mit Windows", "con Windows" , "مع Windows" } },
    { "Ouvrir au survol", { "Open on hover", "Abrir al pasar", "Beim Überfahren öffnen", "Apri al passaggio" , "الفتح عند التمرير" } },
    { "sinon au clic", { "otherwise on click", "si no, con clic", "sonst per Klick", "altrimenti al clic" , "وإلا بالنقر" } },
    { "Délai d'ouverture", { "Opening delay", "Retraso", "Verzögerung", "Ritardo" , "تأخير الفتح" } },
    { "Rapide", { "Fast", "Rápido", "Schnell", "Veloce" , "سريع" } },
    { "Normal", { "Normal", "Normal", "Normal", "Normale" , "عادي" } },
    { "Lent", { "Slow", "Lento", "Langsam", "Lento" , "بطيء" } },
    { "Ouvrir sur", { "Open on", "Abrir en", "Öffnen mit", "Apri su" , "الفتح على" } },
    { "Dernier", { "Last", "Último", "Zuletzt", "Ultimo" , "الأخير" } },
    { "Écran", { "Screen", "Pantalla", "Bildschirm", "Schermo" , "الشاشة" } },
    { "Principal", { "Main", "Principal", "Haupt", "Principale" , "الرئيسية" } },
    { "Cacher en plein écran", { "Hide in full screen", "Ocultar en pantalla completa", "Im Vollbild ausblenden", "Nascondi a schermo intero" , "إخفاء في وضع ملء الشاشة" } },
    { "films, jeux", { "films, games", "películas, juegos", "Filme, Spiele", "film, giochi" , "أفلام، ألعاب" } },
    { "Raccourci sur le bureau", { "Desktop shortcut", "Acceso directo", "Desktop-Verknüpfung", "Collegamento sul desktop" , "اختصار سطح المكتب" } },
    { "présent", { "created", "creado", "vorhanden", "presente" , "موجود" } },
    { "Recréer", { "Recreate", "Recrear", "Neu erstellen", "Ricrea" , "إعادة الإنشاء" } },
    { "Créer", { "Create", "Crear", "Erstellen", "Crea" , "إنشاء" } },
    { "Ouvrir l'île à la fin", { "Open the island when done", "Abrir la isla al terminar", "Insel am Ende öffnen", "Apri l'isola alla fine" , "فتح الجزيرة عند الانتهاء" } },
    { "Visualiseur", { "Visualiser", "Visualizador", "Visualizer", "Visualizzatore" , "المؤثر الصوتي" } },
    { "Couleur du visualiseur", { "Visualiser colour", "Color del visualizador", "Visualizer-Farbe", "Colore visualizzatore" , "لون المؤثر الصوتي" } },
    { "Pochette", { "Artwork", "Portada", "Cover", "Copertina" , "الغلاف" } },
    { "Blanc", { "White", "Blanco", "Weiß", "Bianco" , "أبيض" } },
    { "Noir", { "Black", "Negro", "Schwarz", "Nero" , "أسود" } },
    { "Accent", { "Accent", "Acento", "Akzent", "Accento" , "لون التمييز" } },
    { "Pochette dans la pilule", { "Artwork in the pill", "Portada en la píldora", "Cover in der Pille", "Copertina nella pillola" , "الغلاف في الكبسولة" } },
    { "Barre de volume", { "Volume bar", "Barra de volumen", "Lautstärkeleiste", "Barra del volume" , "شريط الصوت" } },
    { "indisponible", { "unavailable", "no disponible", "nicht verfügbar", "non disponibile" , "غير متاح" } },
    { "Aucun", { "None", "Ninguno", "Keiner", "Nessuno" , "بلا" } },
    { "Carillon", { "Chimes", "Carillón", "Glockenspiel", "Carillon" , "أجراس" } },
    { "Notification", { "Notification", "Notificación", "Hinweis", "Notifica" , "إشعار" } },
    { "Alarme", { "Alarm", "Alarma", "Alarm", "Allarme" , "منبّه" } },
    { "Sonnerie", { "Ring", "Timbre", "Klingeln", "Squillo" , "رنين" } },
    { "Cloche", { "Bell", "Campana", "Glocke", "Campana" , "جرس" } },
    { "La fenêtre n'a pas pu s'ouvrir.\n", { "The window could not be opened.\n", "No se pudo abrir la ventana.\n", "Das Fenster konnte nicht geöffnet werden.\n", "Impossibile aprire la finestra.\n" , "تعذّر فتح النافذة.\n" } },
};

const std::unordered_map<std::string_view, const Entry*>& table()
{
    static const std::unordered_map<std::string_view, const Entry*> map = [] {
        std::unordered_map<std::string_view, const Entry*> m;
        for (const Entry& entry : kEntries) m.emplace(entry.fr, &entry);
        return m;
    }();
    return map;
}
} // namespace

int language_count()
{
    return static_cast<int>(sizeof(kLanguages) / sizeof(kLanguages[0]));
}

const char* language_name(int index)
{
    if (index < 0 || index >= language_count()) index = 0;
    return kLanguages[index];
}

const char* tr(const char* french)
{
    const int language = app.settings.language;
    if (language <= 0 || language >= language_count() || !french) return french;
    const auto& map = table();
    const auto found = map.find(french);
    if (found == map.end()) return french;
    return found->second->other[language - 1];
}

int system_language()
{
#if defined(_WIN32)
    switch (PRIMARYLANGID(GetUserDefaultUILanguage()))
    {
    case LANG_FRENCH: return 0;
    case LANG_SPANISH: return 2;
    case LANG_GERMAN: return 3;
    case LANG_ITALIAN: return 4;
    case LANG_ARABIC: return 5;
    default: return 1; // anglais pour toutes les autres langues
    }
#else
    return 0;
#endif
}
