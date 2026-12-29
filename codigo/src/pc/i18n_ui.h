// Authentic 6-language UI translation table (EN, PT-PT, ES-ES, FR-FR, IT-IT, DE-DE)
// Covers the PC Options Menu, Cheats, Photo Mode, HUD performance bar, Credits, Pause, File Select, Star Select & End Cutscene.

struct UiTranslation {
    const char *en;
    const char *tr[5]; // [0]=PT-PT, [1]=ES-ES, [2]=FR-FR, [3]=IT-IT, [4]=DE-DE
};

static const struct UiTranslation sUiTable[] = {
    // Language selector itself
    { "Language", { "Idioma", "Idioma", "Langue", "Lingua", "Sprache" } },
    { "Menus and dialogs", {
        "Menus e diálogos",
        "Menús y diálogos",
        "Menus et dialogues",
        "Menu e dialoghi",
        "Menüs und Dialoge"
    } },

    // Main menu & page titles
    { "Start game", { "Iniciar jogo", "Iniciar juego", "Commencer", "Avvia gioco", "Spiel starten" } },
    { "Quit game", { "Sair do jogo", "Salir del juego", "Quitter le jeu", "Esci dal gioco", "Spiel beenden" } },
    { "Back to main menu", { "Voltar ao menu inicial", "Volver al menú principal", "Retour au menu principal", "Torna al menu principale", "Zurück zum Hauptmenü" } },
    { "Save and quit", { "Guardar e sair", "Guardar y salir", "Enregistrer et quitter", "Salva ed esci", "Speichern und beenden" } },
    { "Quit without saving", { "Sair sem guardar", "Salir sin guardar", "Quitter sans enregistrer", "Esci senza salvare", "Ohne Speichern beenden" } },
    { "Reset", { "Repor", "Restablecer", "Réinitialiser", "Ripristina", "Zurücksetzen" } },
    { "Photo mode", { "Modo fotografia", "Modo foto", "Mode photo", "Modalità foto", "Fotomodus" } },
    { "Disable all cheats", { "Desativar todos os cheats", "Desactivar todos los trucos", "Désactiver tous les codes", "Disattiva tutti i trucchi", "Alle Cheats deaktivieren" } },
    { "Keep playing", { "Continuar a jogar", "Seguir jugando", "Continuer à jouer", "Continua a giocare", "Weiterspielen" } },
    { "Back", { "Voltar", "Volver", "Retour", "Indietro", "Zurück" } },
    { "Quit", { "Sair", "Salir", "Quitter", "Esci", "Beenden" } },

    { "Graphics", { "Gráficos", "Gráficos", "Graphismes", "Grafica", "Grafik" } },
    { "Quality, screen, weather and effects", {
        "Qualidade, ecrã, clima e efeitos",
        "Calidad, pantalla, clima y efectos",
        "Qualité, écran, météo et effets",
        "Qualità, schermo, meteo ed effetti",
        "Qualität, Bildschirm, Wetter und Effekte"
    } },
    { "Controls", { "Controlos", "Controles", "Commandes", "Comandi", "Steuerung" } },
    { "Keyboard, mouse, gamepad and camera", {
        "Teclado, rato, comando e câmara",
        "Teclado, ratón, mando y cámara",
        "Clavier, souris, manette et caméra",
        "Tastiera, mouse, controller e camera",
        "Tastatur, Maus, Gamepad und Kamera"
    } },
    { "Gameplay", { "Jogabilidade", "Jugabilidad", "Jouabilité", "Gioco", "Gameplay" } },
    { "Extra modes and comfort options", {
        "Modos extra e opções de conforto",
        "Modos extra y opciones de comodidad",
        "Modes bonus et options de confort",
        "Modalità extra e opzioni di comodità",
        "Zusatzmodi und Komfortoptionen"
    } },
    { "Cheats", { "Cheats", "Trucos", "Codes", "Trucchi", "Cheats" } },
    { "Optional fun cheats. All off by default", {
        "Cheats opcionais. Todos desligados de início",
        "Trucos opcionales. Todos apagados al inicio",
        "Codes optionnels. Tous désactivés par défaut",
        "Trucchi opzionali. Tutti spenti all'inizio",
        "Optionale Cheats. Standardmäßig alle aus"
    } },
    { "Credits", { "Créditos", "Créditos", "Crédits", "Crediti", "Mitwirkende" } },
    { "Who made what was used", {
        "Autores dos recursos utilizados",
        "Autores de los recursos usados",
        "Auteurs des ressources utilisées",
        "Autori delle risorse utilizzate",
        "Urheber der verwendeten Inhalte"
    } },
    { "More: screen", { "Mais: ecrã", "Más: pantalla", "Plus: écran", "Altro: schermo", "Mehr: Bildschirm" } },
    { "Filter, edges and what is shown", {
        "Filtro, contornos e informação no ecrã",
        "Filtro, bordes e información en pantalla",
        "Filtre, contours et affichage à l'écran",
        "Filtro, bordi e info sullo schermo",
        "Filter, Kanten und Bildschirmanzeige"
    } },
    { "More: scenery", { "Mais: cenário", "Más: escenario", "Plus: décor", "Altro: scenario", "Mehr: Umgebung" } },
    { "Textures, models, shadows and water", {
        "Texturas, modelos, sombras e água",
        "Texturas, modelos, sombras y agua",
        "Textures, modèles, ombres et eau",
        "Texture, modelli, ombre e acqua",
        "Texturen, Modelle, Schatten und Wasser"
    } },
    { "More: weather and effects", { "Mais: clima e efeitos", "Más: clima y efectos", "Plus: météo et effets", "Altro: meteo ed effetti", "Mehr: Wetter und Effekte" } },
    { "Rain, wind, light and colors", {
        "Chuva, vento, luz e cores",
        "Lluvia, viento, luz y colores",
        "Pluie, vent, lumière et couleurs",
        "Pioggia, vento, luce e colori",
        "Regen, Wind, Licht und Farben"
    } },
    { "Keyboard and mouse", { "Teclado e rato", "Teclado y ratón", "Clavier et souris", "Tastiera e mouse", "Tastatur und Maus" } },
    { "Choose each key", { "Escolhe cada tecla", "Elige cada tecla", "Choisir chaque touche", "Scegli ogni tasto", "Jede Taste belegen" } },
    { "Gamepad", { "Comando", "Mando", "Manette", "Controller", "Gamepad" } },
    { "Choose each button", { "Escolhe cada botão", "Elige cada botón", "Choisir chaque bouton", "Scegli ogni pulsante", "Jede Taste belegen" } },

    // Option values
    { "Off", { "Desligado", "No", "Non", "No", "Aus" } },
    { "On", { "Ligado", "Sí", "Oui", "Sì", "An" } },
    { "Classic", { "Clássico", "Clásico", "Classique", "Classico", "Klassisch" } },
    { "Enhanced", { "Melhorado", "Mejorado", "Amélioré", "Migliorato", "Erweitert" } },
    { "Custom", { "Personalizado", "Personalizado", "Personnalisé", "Personalizzato", "Benutzerdef." } },
    { "PC game", { "Jogo de PC", "Juego de PC", "Jeu PC", "Gioco PC", "PC-Steuerung" } },
    { "Original", { "Original", "Original", "Original", "Originale", "Original" } },
    { "Low", { "Baixa", "Baja", "Basse", "Bassa", "Niedrig" } },
    { "Medium", { "Média", "Media", "Moyenne", "Media", "Mittel" } },
    { "High", { "Alta", "Alta", "Haute", "Alta", "Hoch" } },
    { "Maximum", { "Máxima", "Máxima", "Maximale", "Massima", "Maximal" } },
    { "Automatic", { "Automático", "Automático", "Automatique", "Automatico", "Automatisch" } },
    { "Light", { "Ligeiro", "Ligero", "Léger", "Leggero", "Leicht" } },
    { "Normal", { "Normal", "Normal", "Normal", "Normale", "Normal" } },
    { "Heavy", { "Forte", "Fuerte", "Fort", "Forte", "Stark" } },
    { "Strong", { "Forte", "Fuerte", "Fort", "Forte", "Stark" } },
    { "Always day", { "Sempre dia", "Siempre día", "Toujours jour", "Sempre giorno", "Immer Tag" } },
    { "Sunset", { "Pôr do sol", "Atardecer", "Coucher de soleil", "Tramonto", "Sonnenuntergang" } },
    { "Night", { "Noite", "Noche", "Nuit", "Notte", "Nacht" } },
    { "Dense", { "Densa", "Densa", "Dense", "Fitta", "Dicht" } },
    { "Few", { "Poucas", "Pocas", "Peu", "Poche", "Wenige" } },
    { "Many", { "Muitas", "Muchas", "Beaucoup", "Molte", "Viele" } },
    { "FPS only", { "Só FPS", "Solo FPS", "FPS seuls", "Solo FPS", "Nur FPS" } },
    { "All", { "Tudo", "Todo", "Tout", "Tutto", "Alles" } },
    { "Pixels", { "Píxeis", "Píxeles", "Pixels", "Pixel", "Pixel" } },
    { "Smooth", { "Suave", "Suave", "Lisse", "Morbido", "Weich" } },
    { "Sharp 4x", { "Nítido 4x", "Nítido 4x", "Net 4x", "Nitido 4x", "Scharf 4x" } },
    { "Sharp 8x", { "Nítido 8x", "Nítido 8x", "Net 8x", "Nitido 8x", "Scharf 8x" } },
    { "Sharp 16x", { "Nítido 16x", "Nítido 16x", "Net 16x", "Nitido 16x", "Scharf 16x" } },
    { "Wing", { "Wing Cap", "Wing Cap", "Wing Cap", "Wing Cap", "Wing Cap" } },
    { "Metal", { "Metal Cap", "Metal Cap", "Metal Cap", "Metal Cap", "Metal Cap" } },
    { "Vanish", { "Vanish Cap", "Vanish Cap", "Vanish Cap", "Vanish Cap", "Vanish Cap" } },
    { "Old OpenGL", { "OpenGL antigo", "OpenGL antiguo", "Ancien OpenGL", "Vecchio OpenGL", "Altes OpenGL" } },
    { "Realistic", { "Realista", "Realista", "Réaliste", "Realistico", "Realistisch" } },
    { "original", { "original", "original", "original", "originale", "Original" } },

    // Option names & helps
    { "Visuals", { "Visuais", "Visuales", "Visuels", "Grafica", "Optik" } },
    { "Quality", { "Qualidade", "Calidad", "Qualité", "Qualità", "Qualität" } },
    { "Changes several options at once", {
        "Altera várias opções de uma vez",
        "Cambia varias opciones a la vez",
        "Modifie plusieurs options à la fois",
        "Cambia più opzioni contemporaneamente",
        "Ändert mehrere Optionen auf einmal"
    } },
    { "Full screen", { "Ecrã inteiro", "Pantalla completa", "Plein écran", "Schermo intero", "Vollbild" } },
    { "Also with Cmd and F", { "Também com Cmd e F", "También con Cmd y F", "Aussi avec Cmd et F", "Anche con Cmd e F", "Auch mit Cmd und F" } },
    { "Also with Alt and Enter", { "Também com Alt e Enter", "También con Alt y Enter", "Aussi avec Alt et Entrée", "Anche con Alt e Invio", "Auch mit Alt und Enter" } },
    { "Also with F10", { "Também com F10", "También con F10", "Aussi avec F10", "Anche con F10", "Auch mit F10" } },
    { "Graphics engine", { "Motor gráfico", "Motor gráfico", "Moteur graphique", "Motore grafico", "Grafik-Engine" } },
    { "All look the same. Change if one fails", {
        "Todos têm o mesmo aspeto. Muda se um falhar",
        "Todos se ven igual. Cambia si uno falla",
        "Rendu identique. Changer en cas d'erreur",
        "Aspetto identico. Cambia se uno fallisce",
        "Alle sehen gleich aus. Bei Problemen wechseln"
    } },
    { "Frames per second. 60 is smoother", {
        "Fotogramas por segundo. 60 é mais fluido",
        "Imágenes por segundo. 60 es más fluido",
        "Images par seconde. 60 est plus fluide",
        "Fotogrammi al secondo. 60 è più fluido",
        "Bilder pro Sekunde. 60 ist flüssiger"
    } },
    { "3D resolution", { "Resolução 3D", "Resolución 3D", "Résolution 3D", "Risoluzione 3D", "3D-Auflösung" } },
    { "Every pixel of the screen", { "Todos os píxeis do ecrã", "Todos los píxeles de pantalla", "Tous les pixels de l'écran", "Tutti i pixel dello schermo", "Jedes Pixel des Bildschirms" } },
    { "75 percent. Faster, sharp text", { "75 por cento. Mais rápido, texto nítido", "75 por ciento. Más rápido, texto nítido", "75 pour cent. Plus rapide, texte net", "75 per cento. Più veloce, testo nitido", "75 Prozent. Schneller, scharfer Text" } },
    { "60 percent. Faster, sharp text", { "60 por cento. Mais rápido, texto nítido", "60 por ciento. Más rápido, texto nítido", "60 pour cent. Plus rapide, texte net", "60 per cento. Più veloce, testo nitido", "60 Prozent. Schneller, scharfer Text" } },
    { "Half. The fastest, sharp text", { "Metade. O mais rápido, texto nítido", "Mitad. Lo más rápido, texto nítido", "Moitié. Le plus rapide, texte net", "Metà. Il più veloce, testo nitido", "Halb. Am schnellsten, scharfer Text" } },
    { "This window is small and uses every pixel", { "Janela pequena: usa todos os píxeis", "Ventana pequeña: usa todos los píxeles", "Petite fenêtre: utilise tous les pixels", "Finestra piccola: usa tutti i pixel", "Kleines Fenster nutzt jedes Pixel" } },
    { "Close and reopen the game to change", { "Fecha e volta a abrir o jogo para aplicar", "Cierra y vuelve a abrir el juego", "Fermer et relancer le jeu pour appliquer", "Chiudi e riapri il gioco per applicare", "Spiel neu starten zum Anwenden" } },
    { "Weather", { "Clima", "Clima", "Météo", "Meteo", "Wetter" } },
    { "Automatic: depends on the level", { "Automático: depende do nível", "Automático: depende del nivel", "Automatique: dépend du niveau", "Automatico: dipende dal livello", "Automatisch: je nach Level" } },
    { "Day and night", { "Dia e noite", "Día y noche", "Jour et nuit", "Giorno e notte", "Tag und Nacht" } },
    { "Castle, levels 1, 2, 12, 13. Day: 20 minutes", {
        "Castelo, níveis 1, 2, 12, 13. Dia: 20 minutos",
        "Castillo, niveles 1, 2, 12, 13. Día: 20 min",
        "Château, niv. 1, 2, 12, 13. Jour: 20 min",
        "Castello, liv. 1, 2, 12, 13. Giorno: 20 min",
        "Schloss, Level 1, 2, 12, 13. Tag: 20 Min."
    } },
    { "Scheme", { "Esquema", "Esquema", "Configuration", "Schema", "Schema" } },
    { "Free camera", { "Câmara livre", "Cámara libre", "Caméra libre", "Telecamera libera", "Freie Kamera" } },
    { "Turn with the mouse or the right stick", { "Roda com o rato ou manípulo direito", "Gira con el ratón o el stick derecho", "Tourner à la souris ou au stick droit", "Ruota col mouse o lo stick destro", "Mit Maus oder rechtem Stick drehen" } },
    { "Turn with the right stick", { "Roda com o manípulo direito", "Gira con el stick derecho", "Tourner avec le stick droit", "Ruota con lo stick destro", "Mit rechtem Stick drehen" } },
    { "Camera speed", { "Velocidade da câmara", "Velocidad de cámara", "Vitesse caméra", "Velocità camera", "Kameratempo" } },
    { "Free camera only. From 1 to 10", { "Só câmara livre. De 1 a 10", "Solo cámara libre. De 1 a 10", "Caméra libre uniquement. De 1 à 10", "Solo camera libera. Da 1 a 10", "Nur freie Kamera. Von 1 bis 10" } },
    { "Invert up and down", { "Inverter cima e baixo", "Invertir arriba y abajo", "Inverser haut et bas", "Inverti su e giù", "Hoch/Runter umkehren" } },
    { "Free camera only", { "Apenas câmara livre", "Solo cámara libre", "Caméra libre uniquement", "Solo camera libera", "Nur freie Kamera" } },
    { "Rumble", { "Vibração", "Vibración", "Vibrations", "Vibrazione", "Vibration" } },
    { "Gamepad vibration on impacts and thunder", { "Vibração do comando em impactos e trovões", "Vibración del mando en golpes y truenos", "Vibrations manette aux chocs et tonnerre", "Vibrazione su impatti e tuoni", "Gamepad-Vibration bei Stößen und Donner" } },
    { "Stay in level", { "Ficar no nível", "Seguir en el nivel", "Rester dans le niveau", "Resta nel livello", "Im Level bleiben" } },
    { "Keep playing after collecting a star", { "Continua a jogar após apanhar uma estrela", "Sigue jugando tras coger una estrella", "Continuer à jouer après une étoile", "Continua a giocare dopo una stella", "Nach einem Stern im Level bleiben" } },
    { "No Game Over", { "Sem Game Over", "Sin Game Over", "Pas de Game Over", "Nessun Game Over", "Kein Game Over" } },
    { "Lives never drop below one", { "As vidas nunca descem abaixo de um", "Las vidas nunca bajan de uno", "Les vies ne tombent jamais sous un", "Le vite non scendono mai sotto uno", "Leben fallen nie unter eins" } },
    { "Wall slide", { "Deslizar na parede", "Deslizar en pared", "Glissade murale", "Scivolata su muro", "Wandrutschen" } },
    { "Gentle slide on walls for easier wall kicks", { "Deslize suave nas paredes para saltos fáceis", "Desliza suavemente para saltos de pared", "Glisse douce pour faciliter les sauts muraux", "Scivolata dolce per salti a parete facili", "Sanftes Rutschen für leichtere Wandsprünge" } },

    // Cheats
    { "Moon jump", { "Salto lunar", "Salto lunar", "Saut lunaire", "Salto lunare", "Mondsprung" } },
    { "Hold Jump in midair to rise smoothly", { "Mantém Saltar no ar para subir suavemente", "Mantén Saltar en el aire para subir", "Maintenir Saut en l'air pour monter", "Tieni Salto in aria per salire", "Sprung in der Luft halten zum Steigen" } },
    { "Infinite health", { "Vida infinita", "Salud infinita", "Vie infinie", "Salute infinita", "Unendlich Leben" } },
    { "Full health and underwater air at all times", { "Vida e ar debaixo de água sempre cheios", "Salud y aire bajo el agua siempre llenos", "Vie et air sous l'eau toujours au max", "Salute e aria sott'acqua sempre al max", "Immer volle Gesundheit und Luft" } },
    { "Super speed", { "Super velocidade", "Supervelocidad", "Super vitesse", "Super velocità", "Super-Tempo" } },
    { "Run and swim much faster", { "Corre e nada muito mais depressa", "Corre y nada mucho más rápido", "Courir et nager bien plus vite", "Corri e nuota molto più veloce", "Viel schneller rennen und schwimmen" } },
    { "Super jump", { "Super salto", "Supersalto", "Super saut", "Super salto", "Super-Sprung" } },
    { "Higher jumps on every leap", { "Saltos mais altos em cada pulo", "Saltos más altos en cada brinco", "Sauts plus hauts à chaque bond", "Salti più alti a ogni balzo", "Höhere Sprünge bei jedem Satz" } },
    { "Force cap", { "Escolher Cap", "Elegir Cap", "Choisir Cap", "Scegli Cap", "Cap erzwingen" } },
    { "Wear Wing, Metal or Vanish cap anywhere", {
        "Usa Wing, Metal ou Vanish Cap em qualquer lado",
        "Usa Wing, Metal o Vanish Cap en cualquier sitio",
        "Porte Wing, Metal ou Vanish Cap partout",
        "Indossa Wing, Metal o Vanish Cap ovunque",
        "Trage Wing-, Metal- oder Vanish Cap überall"
    } },
    { "Infinite cap timer", { "Cap infinito", "Cap infinito", "Cap infinie", "Cap infinito", "Cap unendlich" } },
    { "Active cap power never runs out", {
        "O poder do Cap ativo nunca acaba",
        "El poder del Cap activo nunca se agota",
        "Le pouvoir de la Cap ne s'épuise jamais",
        "Il potere del Cap attivo non scade mai",
        "Aktive Cap-Kraft läuft nie ab"
    } },
    { "Unlock castle doors", { "Abrir portas do castelo", "Abrir puertas del castillo", "Ouvrir portes du château", "Apri porte del castello", "Schlosstüren öffnen" } },
    { "Open star and key doors without editing your save", {
        "Abre portas de estrelas e chaves sem alterar o save",
        "Abre puertas sin modificar tu partida",
        "Ouvrir toutes les portes sans toucher la sauvegarde",
        "Apri tutte le porte senza alterare il salvataggio",
        "Öffnet alle Türen ohne den Spielstand zu ändern"
    } },

    // Screen / Scenery / Effects options
    { "Show on screen", { "Mostrar no ecrã", "Mostrar en pantalla", "Afficher à l'écran", "Mostra su schermo", "Am Bildschirm zeigen" } },
    { "FPS, refresh rate, resolution and filter", { "FPS, taxa de atualização, resolução e filtro", "FPS, tasa de refresco, resolución y filtro", "FPS, taux de rafraîchissement, résolution, filtre", "FPS, frequenza, risoluzione e filtro", "FPS, Bildrate, Auflösung und Filter" } },
    { "Refresh rate", { "Taxa de atualização", "Tasa de refresco", "Fréquence d'écran", "Frequenza schermo", "Bildwiederholrate" } },
    { "Chosen in the system settings", { "Definida nas definições do sistema", "Elegida en los ajustes del sistema", "Réglée dans les paramètres système", "Scelta nelle impostazioni di sistema", "In den Systemeinstellungen gewählt" } },
    { "Texture filter", { "Filtro de texturas", "Filtro de texturas", "Filtre de textures", "Filtro texture", "Texturfilter" } },
    { "Sharp: better far away. Pixels: like the old days", { "Nítido: melhor ao longe. Píxeis: aspeto antigo", "Nítido: mejor de lejos. Píxeles: estilo clásico", "Net: mieux au loin. Pixels: comme autrefois", "Nitido: meglio lontano. Pixel: come un tempo", "Scharf: besser fern. Pixel: wie früher" } },
    { "Smooth edges", { "Suavizar contornos", "Suavizar bordes", "Anticrénelage", "Bordi morbidi", "Kantenglättung" } },
    { "Less jagged edges", { "Menos serrilhado nos contornos", "Menos dientes de sierra", "Moins d'effet d'escalier", "Meno bordi seghettati", "Weniger Treppeneffekte" } },
    { "See farther", { "Ver mais longe", "Ver más lejos", "Voir plus loin", "Vedi più lontano", "Weiter sehen" } },
    { "Objects and scenery at any distance", { "Objetos e cenário a qualquer distância", "Objetos y escenario a cualquier distancia", "Objets et décor à toute distance", "Oggetti e scenario a ogni distanza", "Objekte und Umgebung auf jede Distanz" } },
    { "Animated icons", { "Ícones animados", "Iconos animados", "Icônes animées", "Icone animate", "Animierte Symbole" } },
    { "Head, coin and star in 3D on screen", { "Cabeça, moeda e estrela em 3D no ecrã", "Cabeza, moneda y estrella en 3D en pantalla", "Tête, pièce et étoile en 3D à l'écran", "Testa, moneta e stella in 3D su schermo", "Kopf, Münze und Stern in 3D am Bildschirm" } },
    { "Auto-hide HUD", { "Ocultar HUD", "Ocultar HUD", "Masquer le HUD", "Nascondi HUD", "HUD ausblenden" } },
    { "Hides counters when nothing changes", { "Esconde contadores quando nada muda", "Oculta contadores cuando nada cambia", "Masque les compteurs quand rien ne change", "Nasconde i contatori se nulla cambia", "Blendet Anzeigen bei Ruhe aus" } },
    { "Red coins HUD", { "Red Coins HUD", "Red Coins HUD", "Red Coins HUD", "Red Coins HUD", "Red Coins HUD" } },
    { "Shows collected red coins during a course", {
        "Mostra as Red Coins apanhadas no nível",
        "Muestra las Red Coins cogidas en el nivel",
        "Affiche les Red Coins obtenues dans le niveau",
        "Mostra le Red Coins raccolte nel livello",
        "Zeigt gesammelte Red Coins im Level"
    } },
    { "Clock and weather HUD", {
        "Relógio e clima no HUD",
        "Reloj y clima en el HUD",
        "Horloge et météo HUD",
        "Orologio e meteo HUD",
        "Uhr und Wetter im HUD"
    } },
    { "Shows time of day and weather icon outdoors", {
        "Mostra a hora do dia e o ícone do clima no exterior",
        "Muestra la hora del día y el icono del clima en exteriores",
        "Affiche l'heure et l'icône météo en extérieur",
        "Mostra ora del giorno e icona meteo all'aperto",
        "Zeigt Tageszeit und Wettersymbol im Freien"
    } },
    { "Speedrun timer", { "Cronómetro speedrun", "Cronómetro speedrun", "Chrono speedrun", "Timer speedrun", "Speedrun-Timer" } },
    { "Shows a live timer during play", { "Mostra um cronómetro ao vivo ao jogar", "Muestra un cronómetro al jugar", "Affiche un chronomètre en jeu", "Mostra un cronometro durante il gioco", "Zeigt eine Live-Stoppuhr beim Spielen" } },
    { "Menu at start", { "Menu ao iniciar", "Menú al iniciar", "Menu au démarrage", "Menu all'avvio", "Startmenü zeigen" } },
    { "Shows the menu before the game", { "Mostra o menu antes de o jogo começar", "Muestra el menú antes del juego", "Affiche le menu avant le jeu", "Mostra il menu prima del gioco", "Zeigt das Menü vor Spielbeginn" } },
    { "Textures", { "Texturas", "Texturas", "Textures", "Texture", "Texturen" } },
    { "Surfaces made from photographs", { "Superfícies feitas a partir de fotografias", "Superficies hechas con fotografías", "Surfaces issues de photographies", "Superfici tratte da fotografie", "Oberflächen aus Fotografien" } },
    { "Characters", { "Personagens", "Personajes", "Personnages", "Personaggi", "Charaktere" } },
    { "High definition models", { "Modelos em alta definição", "Modelos en alta definición", "Modèles haute définition", "Modelli ad alta definizione", "Hochauflösende Modelle" } },
    { "Relief", { "Relevo", "Relieve", "Relief", "Rilievo", "Relief" } },
    { "Depth of the stones and the ground", { "Profundidade das pedras e do chão", "Profundidad de piedras y suelo", "Profondeur des pierres et du sol", "Profondità di pietre e terreno", "Tiefe von Steinen und Boden" } },
    { "3D grass", { "Relva 3D", "Hierba 3D", "Herbe 3D", "Erba 3D", "3D-Gras" } },
    { "Moves with the wind and your steps", { "Mexe com o vento e os teus passos", "Se mueve con el viento y tus pasos", "Bouge avec le vent et vos pas", "Si muove col vento e i tuoi passi", "Bewegt sich im Wind und bei Schritten" } },
    { "Real trees", { "Árvores reais", "Árboles reales", "Vrais arbres", "Alberi reali", "Echte Bäume" } },
    { "With leaves, wind, rain and snow", { "Com folhas, vento, chuva e neve", "Con hojas, viento, lluvia y nieve", "Avec feuilles, vent, pluie et neige", "Con foglie, vento, pioggia e neve", "Mit Blättern, Wind, Regen und Schnee" } },
    { "Real shadows", { "Sombras reais", "Sombras reales", "Vraies ombres", "Ombre reali", "Echte Schatten" } },
    { "In the shape of the characters", { "Com a forma das personagens e cenário", "Con la forma de personajes y entorno", "Avec la forme des personnages et décors", "Con la forma di personaggi e scenario", "In der Form von Figuren und Umgebung" } },
    { "Footprints", { "Pegadas", "Huellas", "Empreintes", "Impronte", "Fußspuren" } },
    { "And slide marks, on soft ground", { "E marcas de deslize em solo macio", "Y marcas de deslizamiento en suelo blando", "Et traces de glisse sur sol mou", "E segni di scivolata su terreno morbido", "Und Rutschspuren auf weichem Boden" } },
    { "Puddles and mud", { "Poças e lama", "Charcos y barro", "Flaques et boue", "Pozzanghere e fango", "Pfützen und Matsch" } },
    { "When it rains, and the mud stays after", { "Quando chove, e a lama fica depois", "Cuando llueve, y el barro queda después", "Quand il pleut, et la boue reste après", "Quando piove, e il fango resta dopo", "Bei Regen, und Matsch bleibt danach" } },
    { "Stars and coins", { "Power Stars e moedas", "Power Stars y monedas", "Power Stars et pièces", "Power Stars e monete", "Power Stars und Münzen" } },
    { "Brighter colors, light and sparkles", { "Cores mais vivas, luz e brilhos", "Colores más vivos, luz y destellos", "Couleurs vives, lumière et éclats", "Colori vivi, luce e scintille", "Kräftigere Farben, Licht und Glanz" } },
    { "Player and weather", { "Jogador e clima", "Jugador y clima", "Joueur et météo", "Giocatore e meteo", "Spieler und Wetter" } },
    { "Gets wet or snowy, and the cap moves", { "Fica molhado ou com neve e o Cap mexe", "Se moja o llena de nieve y el Cap se mueve", "Mouillé ou enneigé, et la Cap bouge", "Si bagna o inneva e il Cap si muove", "Wird nass/verschneit und Cap bewegt sich" } },
    { "Realistic water", { "Água realista", "Agua realista", "Eau réaliste", "Acqua realistica", "Realistisches Wasser" } },
    { "Waves, reflections and depth", { "Ondas, reflexos e profundidade", "Olas, reflejos y profundidad", "Vagues, reflets et profondeur", "Onde, riflessi e profondità", "Wellen, Spiegelungen und Tiefe" } },
    { "Rain", { "Chuva", "Lluvia", "Pluie", "Pioggia", "Regen" } },
    { "Only where rain makes sense", { "Apenas onde a chuva faz sentido", "Solo donde la lluvia tiene sentido", "Uniquement là où la pluie a du sens", "Solo dove la pioggia ha senso", "Nur dort, wo Regen sinnvoll ist" } },
    { "Moving clouds", { "Nuvens em movimento", "Nubes en movimiento", "Nuages mouvants", "Nuvole in movimento", "Ziehende Wolken" } },
    { "Move with the wind and darken with rain", { "Mexem com o vento e escurecem com chuva", "Se mueven con el viento y oscurecen con lluvia", "Suivent le vent et s'assombrissent à la pluie", "Si muovono col vento e scuriscono con pioggia", "Ziehen im Wind und dunkeln bei Regen" } },
    { "Wind", { "Vento", "Viento", "Vent", "Vento", "Wind" } },
    { "Leaves, sand and gusts", { "Folhas, areia e rajadas", "Hojas, arena y ráfagas", "Feuilles, sable et rafales", "Foglie, sabbia e raffiche", "Blätter, Sand und Böen" } },
    { "Wind pushes", { "O vento empurra", "El viento empuja", "Le vent pousse", "Il vento spinge", "Wind schiebt" } },
    { "Only strong wind, and only a little", { "Só vento forte, e apenas um pouco", "Solo viento fuerte, y solo un poco", "Seulement par vent fort, très légèrement", "Solo vento forte, e solo un poco", "Nur bei starkem Wind, ganz leicht" } },
    { "Ambient audio", { "Som ambiente", "Audio ambiental", "Audio ambiant", "Audio ambientale", "Umgebungsklang" } },
    { "Thunder, birds, crickets and underwater sound", { "Trovões, pássaros, grilos e som subaquático", "Truenos, pájaros, grillos y sonido bajo el agua", "Tonnerre, oiseaux, grillons et sons sous-marins", "Tuoni, uccelli, grilli e suoni subacquei", "Donner, Vögel, Grillen und Unterwasser" } },
    { "Particles", { "Partículas", "Partículas", "Particules", "Particelle", "Partikel" } },
    { "Drops, flakes, sand, leaves and bubbles", { "Gotas, flocos, areia, folhas e bolhas", "Gotas, copos, arena, hojas y burbujas", "Gouttes, flocons, sable, feuilles et bulles", "Gocce, fiocchi, sabbia, foglie e bolle", "Tropfen, Flocken, Sand, Blätter, Blasen" } },
    { "Distant haze", { "Névoa distante", "Neblina lejana", "Brume lointaine", "Foschia lontana", "Ferne Nebel" } },
    { "Gives distance to the mountains", { "Dá profundidade às montanhas ao longe", "Da profundidad a las montañas lejanas", "Donne de la profondeur aux montagnes", "Dà profondità alle montagne lontane", "Verleiht fernen Bergen Tiefe" } },
    { "Contact shadows", { "Sombras de contacto", "Sombras de contacto", "Ombres de contact", "Ombre di contatto", "Kontaktschatten" } },
    { "Darkens corners and where things touch", { "Escurece cantos e zonas de contacto", "Oscurece esquinas y puntos de contacto", "Assombrit les coins et zones de contact", "Scurisce angoli e punti di contatto", "Dunkelt Ecken und Kontaktstellen ab" } },
    { "Glow", { "Brilho", "Resplandor", "Éclat", "Bagliore", "Leuchten" } },
    { "Light around very bright things", { "Halo de luz em objetos muito brilhantes", "Halo de luz en objetos muy brillantes", "Halo lumineux autour des objets brillants", "Alone luminoso sugli oggetti brillanti", "Lichtschein um sehr helle Objekte" } },
    { "Vivid colors", { "Cores vivas", "Colores vivos", "Couleurs vives", "Colori vividi", "Lebendige Farben" } },
    { "More color and contrast", { "Mais cor e contraste", "Más color y contraste", "Plus de couleur et de contraste", "Più colore e contrasto", "Mehr Farbe und Kontrast" } },

    // Actions / Controls
    { "Move forward", { "Avançar", "Avanzar", "Avancer", "Avanti", "Vorwärts" } },
    { "Move back", { "Recuar", "Retroceder", "Reculer", "Indietro", "Rückwärts" } },
    { "Move left", { "Mover à esquerda", "Ir a la izquierda", "Aller à gauche", "Sinistra", "Links" } },
    { "Move right", { "Mover à direita", "Ir a la derecha", "Aller à droite", "Destra", "Rechts" } },
    { "Jump", { "Saltar", "Saltar", "Sauter", "Salta", "Springen" } },
    { "Attack and grab", { "Atacar e agarrar", "Atacar y coger", "Attaquer et saisir", "Attacca e afferra", "Angreifen und greifen" } },
    { "Crouch", { "Agachar", "Agacharse", "S'accroupir", "Accovacciati", "Ducken" } },
    { "Pause", { "Pausa", "Pausa", "Pause", "Pausa", "Pause" } },
    { "Camera: up", { "Câmara: cima", "Cámara: arriba", "Caméra: haut", "Camera: su", "Kamera: hoch" } },
    { "Camera: down", { "Câmara: baixo", "Cámara: abajo", "Caméra: bas", "Camera: giù", "Kamera: runter" } },
    { "Camera: left", { "Câmara: esquerda", "Cámara: izquierda", "Caméra: gauche", "Camera: sinistra", "Kamera: links" } },
    { "Camera: right", { "Câmara: direita", "Cámara: derecha", "Caméra: droite", "Camera: destra", "Kamera: rechts" } },
    { "Camera: mode", { "Câmara: modo", "Cámara: modo", "Caméra: mode", "Camera: modalità", "Kamera: Modus" } },

    // Dynamic help & footer lines
    { "Original 1996 look. All mods off (F2 toggles)", {
        "Aspeto original de 1996. Mods desligados (F2)",
        "Aspecto original de 1996. Mods apagados (F2)",
        "Style original 1996. Mods désactivés (F2)",
        "Aspetto originale 1996. Mod spenti (F2)",
        "Original-Look von 1996. Alle Mods aus (F2)"
    } },
    { "All mods, shaders and effects on (F2 toggles)", {
        "Todos os mods, shaders e efeitos ligados (F2)",
        "Todos los mods, shaders y efectos activos (F2)",
        "Tous les mods, shaders et effets activés (F2)",
        "Tutti i mod, shader ed effetti attivi (F2)",
        "Alle Mods, Shader und Effekte an (F2)"
    } },
    { "Your own mix. Change for Classic or Enhanced", {
        "Mistura própria. Muda para Clássico ou Melhorado",
        "Mezcla propia. Cambia a Clásico o Mejorado",
        "Mélange perso. Passer en Classique ou Amélioré",
        "Mix personale. Cambia in Classico o Migliorato",
        "Eigener Mix. Wechsel für Klassisch/Erweitert"
    } },
    { "WASD, Space jumps, Shift crouches, Enter pauses", {
        "WASD, Espaço salta, Shift agacha, Enter pausa",
        "WASD, Espacio salta, Shift agacha, Enter pausa",
        "WASD, Espace saute, Shift accroupi, Entrée pause",
        "WASD, Spazio salta, Shift accovaccia, Invio pausa",
        "WASD, Leertaste springt, Shift duckt, Enter Pause"
    } },
    { "WASD, L jumps, comma attacks, K crouches", {
        "WASD, L salta, vírgula ataca, K agacha",
        "WASD, L salta, coma ataca, K agacha",
        "WASD, L saute, virgule attaque, K s'accroupit",
        "WASD, L salta, virgola attacca, K accovaccia",
        "WASD, L springt, Komma greift an, K duckt"
    } },
    { "Your own keys. Changing resets to a scheme", {
        "Teclas próprias. Mudar repõe um esquema",
        "Teclas propias. Cambiar restablece un esquema",
        "Touches perso. Changer réinitialise le schéma",
        "Tasti personali. Cambiare ripristina uno schema",
        "Eigene Tasten. Wechsel lädt ein Schema"
    } },
    { "Press the new button", { "Carrega no novo botão", "Pulsa el nuevo botón", "Appuie sur le nouveau bouton", "Premi il nuovo pulsante", "Neue Taste drücken" } },
    { "Press the key or the mouse button", { "Carrega na tecla ou botão do rato", "Pulsa la tecla o botón del ratón", "Appuie sur une touche ou bouton souris", "Premi un tasto o pulsante del mouse", "Taste oder Maustaste drücken" } },
    { "Connect a gamepad to change the buttons", { "Liga um comando para mudar os botões", "Conecta un mando para cambiar botones", "Branche une manette pour changer les boutons", "Collega un controller per cambiare i tasti", "Gamepad anschließen zum Ändern" } },
    { "If already in use, they swap places", { "Se já estiver em uso, trocam de lugar", "Si ya está en uso, intercambian sitio", "Si déjà utilisée, elles s'échangent", "Se già in uso, si scambiano di posto", "Bei Doppelbelegung wird getauscht" } },
    { "The stars and keys you already have", { "Guarda as estrelas e chaves já obtidas", "Guarda las estrellas y llaves obtenidas", "Garde les étoiles et clés déjà obtenues", "Salva le stelle e chiavi già ottenute", "Speichert gesammelte Sterne und Schlüssel" } },
    { "Keeps what was last saved", { "Mantém o último progresso guardado", "Mantiene lo último guardado", "Conserve la dernière sauvegarde", "Mantiene l'ultimo salvataggio", "Behält den letzten Spielstand" } },
    { "Back to the defaults", { "Voltar às predefinições", "Volver a los valores iniciales", "Revenir aux valeurs par défaut", "Torna ai valori predefiniti", "Auf Standard zurücksetzen" } },
    { "The PC game scheme", { "O esquema de jogo de PC", "El esquema de juego de PC", "Le schéma jeu PC", "Lo schema gioco PC", "Das PC-Steuerungsschema" } },
    { "Freeze the game and move the camera freely (F3)", { "Congela o jogo e move a câmara livremente (F3)", "Congela el juego y mueve la cámara libre (F3)", "Fige le jeu et déplace la caméra librement (F3)", "Blocca il gioco e muovi la camera (F3)", "Friert das Spiel für freie Kamera ein (F3)" } },
    { "Turn off every cheat at once", { "Desliga todos os cheats de uma vez", "Desactiva todos los trucos a la vez", "Désactive tous les codes d'un coup", "Disattiva tutti i trucchi insieme", "Schaltet alle Cheats auf einmal aus" } },
    { "Arrows or wheel: see more    Esc: back", {
        "Setas ou roda: ver mais    Esc: voltar",
        "Flechas o rueda: ver más    Esc: volver",
        "Flèches ou molette: défiler    Échap: retour",
        "Frecce o rotella: scorri    Esc: indietro",
        "Pfeile/Mausrad: scrollen    Esc: zurück"
    } },
    { "Arrows: choose    Enter: confirm", {
        "Setas: escolher    Enter: confirmar",
        "Flechas: elegir    Enter: confirmar",
        "Flèches: choisir    Entrée: confirmer",
        "Frecce: scegli    Invio: conferma",
        "Pfeile: wählen    Enter: bestätigen"
    } },
    { "Esc: cancel", { "Esc: cancelar", "Esc: cancelar", "Échap: annuler", "Esc: annulla", "Esc: abbrechen" } },
    { "Enter: change    Delete: clear    Esc: back", {
        "Enter: mudar    Delete: limpar    Esc: voltar",
        "Enter: cambiar    Supr: borrar    Esc: volver",
        "Entrée: changer    Suppr: effacer    Échap: retour",
        "Invio: cambia    Canc: pulisci    Esc: indietro",
        "Enter: ändern    Entf: löschen    Esc: zurück"
    } },
    { "Arrows or mouse: choose    Enter: open", {
        "Setas ou rato: escolher    Enter: abrir",
        "Flechas o ratón: elegir    Enter: abrir",
        "Flèches ou souris: choisir    Entrée: ouvrir",
        "Frecce o mouse: scegli    Invio: apri",
        "Pfeile/Maus: wählen    Enter: öffnen"
    } },
    { "Arrows or mouse: choose and change    Esc: back", {
        "Setas ou rato: escolher e mudar    Esc: voltar",
        "Flechas o ratón: elegir y cambiar    Esc: volver",
        "Flèches ou souris: choisir/changer    Échap: retour",
        "Frecce o mouse: scegli e cambia    Esc: indietro",
        "Pfeile/Maus: wählen/ändern    Esc: zurück"
    } },
    { "Fan project, not affiliated with Nintendo", {
        "Projeto de fãs, sem afiliação à Nintendo",
        "Proyecto fan, sin afiliación con Nintendo",
        "Projet de fans, non affilié à Nintendo",
        "Progetto fan, non affiliato a Nintendo",
        "Fanprojekt, nicht mit Nintendo verbunden"
    } },
    { "Menu, controls and quit: ", {
        "Menu, controlos e sair: ",
        "Menú, controles y salir: ",
        "Menu, commandes et quitter: ",
        "Menu, comandi ed esci: ",
        "Menü, Steuerung und Beenden: "
    } },
    { "Filter: ", { "Filtro: ", "Filtro: ", "Filtre: ", "Filtro: ", "Filter: " } },

    // Toasts & Photo Mode
    { "Visuals: Classic", { "Visuais: Clássico", "Visuales: Clásico", "Visuels: Classique", "Grafica: Classico", "Optik: Klassisch" } },
    { "Visuals: Enhanced", { "Visuais: Melhorado", "Visuales: Mejorado", "Visuels: Amélioré", "Grafica: Migliorato", "Optik: Erweitert" } },
    { "Photo: WASD fly, C camera, T time, G weather, F bokeh, P PNG, F3 exit", {
        "Foto: WASD voar, C câmara, T hora, G clima, F foco, P PNG, F3 sair",
        "Foto: WASD volar, C cámara, T hora, G clima, F bokeh, P PNG, F3 salir",
        "Photo: WASD vol, C caméra, T heure, G météo, F flou, P PNG, F3 quitter",
        "Foto: WASD vola, C camera, T ora, G meteo, F sfoca, P PNG, F3 esci",
        "Foto: WASD Flug, C Kamera, T Zeit, G Wetter, F Bokeh, P PNG, F3 Ende"
    } },
    { "Camera: Free", { "Câmara: Livre", "Cámara: Libre", "Caméra: Libre", "Camera: Libera", "Kamera: Frei" } },
    { "Camera: Smooth flyover", { "Câmara: Voo suave", "Cámara: Vuelo suave", "Caméra: Survol fluide", "Camera: Volo fluido", "Kamera: Sanfter Flug" } },
    { "Camera: Cinematic orbit", { "Câmara: Órbita cinemat.", "Cámara: Órbita cinemát.", "Caméra: Orbite ciné", "Camera: Orbita cinema", "Kamera: Kino-Orbit" } },
    { "Saved screenshot to screenshots/", {
        "Captura guardada em screenshots/",
        "Captura guardada en screenshots/",
        "Capture enregistrée dans screenshots/",
        "Screenshot salvato in screenshots/",
        "Screenshot gespeichert in screenshots/"
    } },
    { "Saved PNG to screenshots/", {
        "PNG guardado em screenshots/",
        "PNG guardado en screenshots/",
        "PNG enregistré dans screenshots/",
        "PNG salvato in screenshots/",
        "PNG gespeichert in screenshots/"
    } },
    { "Photo UI visible (H to hide)", {
        "Interface visível (H para ocultar)",
        "Interfaz visible (H para ocultar)",
        "Interface visible (H pour masquer)",
        "Interfaccia visibile (H nasconde)",
        "Foto-UI sichtbar (H ausblenden)"
    } },
    { "Time: Always day", { "Hora: Sempre dia", "Hora: Siempre día", "Heure: Toujours jour", "Ora: Sempre giorno", "Zeit: Immer Tag" } },
    { "Time: Automatic", { "Hora: Automático", "Hora: Automático", "Heure: Automatique", "Ora: Automatico", "Zeit: Automatisch" } },
    { "Time: Sunset", { "Hora: Pôr do sol", "Hora: Atardecer", "Heure: Coucher de soleil", "Ora: Tramonto", "Zeit: Sonnenuntergang" } },
    { "Time: Night", { "Hora: Noite", "Hora: Noche", "Heure: Nuit", "Ora: Notte", "Zeit: Nacht" } },
    { "Weather: Automatic", { "Clima: Automático", "Clima: Automático", "Météo: Automatique", "Meteo: Automatico", "Wetter: Automatisch" } },
    { "Weather: Clear", { "Clima: Limpo", "Clima: Despejado", "Météo: Dégagé", "Meteo: Sereno", "Wetter: Klar" } },
    { "Weather: Light", { "Clima: Ligeiro", "Clima: Ligero", "Météo: Léger", "Meteo: Leggero", "Wetter: Leicht" } },
    { "Weather: Normal", { "Clima: Normal", "Clima: Normal", "Météo: Normal", "Meteo: Normale", "Wetter: Normal" } },
    { "Weather: Heavy", { "Clima: Forte", "Clima: Fuerte", "Météo: Fort", "Meteo: Forte", "Wetter: Stark" } },
    { "Bokeh DoF: Off", { "Desfoque Bokeh: Desligado", "Desenfoque Bokeh: No", "Flou Bokeh: Non", "Sfocatura Bokeh: No", "Bokeh-Tiefe: Aus" } },
    { "Bokeh DoF: Soft", { "Desfoque Bokeh: Suave", "Desenfoque Bokeh: Suave", "Flou Bokeh: Doux", "Sfocatura Bokeh: Morbida", "Bokeh-Tiefe: Sanft" } },
    { "Bokeh DoF: Strong", { "Desfoque Bokeh: Forte", "Desenfoque Bokeh: Fuerte", "Flou Bokeh: Fort", "Sfocatura Bokeh: Forte", "Bokeh-Tiefe: Stark" } },

    // Credits section headers
    { "Original game", { "Jogo original", "Juego original", "Jeu original", "Gioco originale", "Originalspiel" } },
    { "Code", { "Código", "Código", "Code", "Codice", "Code" } },
    { "Scenery textures", { "Texturas do cenário", "Texturas del escenario", "Textures du décor", "Texture dello scenario", "Umgebungstexturen" } },
    { "Icons, skies and other images", { "Ícones, céus e outras imagens", "Iconos, cielos y otras imágenes", "Icônes, ciels et autres images", "Icone, cieli e altre immagini", "Symbole, Himmel und Bilder" } },
    { "Characters and objects", { "Personagens e objetos", "Personajes y objetos", "Personnages et objets", "Personaggi e oggetti", "Figuren und Objekte" } },
    { "Made for Eight Reds", { "Feito para Eight Reds", "Hecho para Eight Reds", "Créé pour Eight Reds", "Creato per Eight Reds", "Erstellt für Eight Reds" } },
    { "Note", { "Nota", "Nota", "Note", "Nota", "Hinweis" } },
    { "Fan project, not affiliated with Nintendo.", {
        "Projeto de fãs, sem afiliação à Nintendo.",
        "Proyecto fan, sin afiliación con Nintendo.",
        "Projet de fans, non affilié à Nintendo.",
        "Progetto fan, non affiliato a Nintendo.",
        "Fanprojekt, nicht mit Nintendo verbunden."
    } },

    // SM64 In-Game Pause / Save / Star Select / File Select / End Cutscene strings
    { "COURSE", { "NÍVEL", "NIVEL", "NIVEAU", "LIVELLO", "KURS" } },
    { "MY SCORE", { "PONTOS", "RÉCORD", "SCORE", "RECORD", "REKORD" } },
    { "HI SCORE", { "RECORDE", "MÁXIMO", "RECORD", "TOP", "BESTE" } },
    { "CONTINUE", { "CONTINUAR", "CONTINUAR", "CONTINUER", "CONTINUA", "WEITER" } },
    { "EXIT COURSE", { "SAIR DO NÍVEL", "SALIR DEL NIVEL", "QUITTER NIVEAU", "ESCI DAL LIVELLO", "KURS VERLASSEN" } },
    { "SET CAMERA ANGLE WITH R", { "ÂNGULO DA CÂMARA COM R", "ÁNGULO DE CÁMARA CON R", "ANGLE DE CAMÉRA AVEC R", "ANGOLO CAMERA CON R", "KAMERAWINKEL MIT R" } },
    { "(NORMAL)(UP-CLOSE)", { "(NORMAL)(PERTO)", "(NORMAL)(CERCA)", "(NORMAL)(PROCHE)", "(NORMALE)(VICINO)", "(NORMAL)(NAH)" } },
    { "(NORMAL)(FIXED)", { "(NORMAL)(FIXA)", "(NORMAL)(FIJA)", "(NORMAL)(FIXE)", "(NORMALE)(FISSA)", "(NORMAL)(FEST)" } },
    { "SAVE & CONTINUE", { "GUARDAR E CONTINUAR", "GUARDAR Y CONTINUAR", "SAUVER ET CONTINUER", "SALVA E CONTINUA", "SPEICHERN & WEITER" } },
    { "SAVE & QUIT", { "GUARDAR E SAIR", "GUARDAR Y SALIR", "SAUVER ET QUITTER", "SALVA ED ESCI", "SPEICHERN & ENDE" } },
    { "CONTINUE, DON'T SAVE", { "CONTINUAR SEM GUARDAR", "SEGUIR SIN GUARDAR", "CONTINUER SANS SAUVER", "CONTINUA SENZA SALVARE", "WEITER OHNE SPEICHERN" } },
    { "CONGRATULATIONS!", { "PARABÉNS!", "¡ENHORABUENA!", "FÉLICITATIONS!", "CONGRATULAZIONI!", "GLÜCKWUNSCH!" } },
    { "SELECT FILE", { "ESCOLHER FICHEIRO", "ELEGIR ARCHIVO", "CHOISIR FICHIER", "SCEGLI FILE", "DATEI WÄHLEN" } },
    { "SCORE", { "PONTOS", "RÉCORD", "SCORE", "PUNTI", "REKORD" } },
    { "COPY", { "COPIAR", "COPIAR", "COPIER", "COPIA", "KOPIEREN" } },
    { "ERASE", { "APAGAR", "BORRAR", "EFFACER", "CANCELLA", "LÖSCHEN" } },
    { "RETURN", { "VOLTAR", "VOLVER", "RETOUR", "INDIETRO", "ZURÜCK" } },
    { "CHECK SCORE", { "VER PONTOS", "VER RÉCORD", "VOIR SCORE", "VEDI PUNTI", "REKORD" } },
    { "COPY FILE", { "COPIAR FICHEIRO", "COPIAR ARCHIVO", "COPIER FICHIER", "COPIA FILE", "KOPIEREN" } },
    { "ERASE FILE", { "APAGAR FICHEIRO", "BORRAR ARCHIVO", "EFFACER FICHIER", "CANCELLA FILE", "LÖSCHEN" } },
    { "CHECK FILE", { "VER FICHEIRO", "VER ARCHIVO", "VOIR FICHIER", "VEDI FILE", "DATEI PRÜFEN" } },
    { "NO SAVED DATA EXISTS", { "SEM DADOS GUARDADOS", "NO HAY DATOS GUARDADOS", "AUCUNE DONNÉE SAUVÉE", "NESSUN DATO SALVATO", "KEINE DATEN VORHANDEN" } },
    { "COPY IT TO WHERE?", { "COPIAR PARA ONDE?", "¿COPIAR A DÓNDE?", "COPIER OÙ?", "COPIARE DOVE?", "WOHIN KOPIEREN?" } },
    { "COPYING COMPLETED", { "CÓPIA CONCLUÍDA", "COPIA COMPLETADA", "COPIE TERMINÉE", "COPIA COMPLETATA", "KOPIEREN FERTIG" } },
    { "SAVED DATA EXISTS", { "JÁ EXISTEM DADOS", "YA EXISTEN DATOS", "DONNÉES EXISTANTES", "DATI GIÀ PRESENTI", "DATEN VORHANDEN" } },
    { "NO EMPTY FILE", { "SEM FICHEIRO VAZIO", "SIN ARCHIVO VACÍO", "AUCUN FICHIER VIDE", "NESSUN FILE VUOTO", "KEINE LEERE DATEI" } },
    { "YES", { "SIM", "SÍ", "OUI", "SÌ", "JA" } },
    { "NO", { "NÃO", "NO", "NON", "NO", "NEIN" } },
    { "SURE?", { "CERTEZA?", "¿SEGURO?", "SÛR?", "SICURO?", "SICHER?" } },
    { "STEREO", { "ESTÉREO", "ESTÉREO", "STÉRÉO", "STEREO", "STEREO" } },
    { "MONO", { "MONO", "MONO", "MONO", "MONO", "MONO" } },
    { "HEADSET", { "AUSCULT.", "CASCOS", "CASQUE", "CUFFIE", "KOPFHÖRER" } },
    { "NEW", { "NOVO", "NUEVO", "NOUVEAU", "NUOVO", "NEU" } },
    { "JUST ERASED", { "APAGADO", "BORRADO", "EFFACÉ", "CANCELLATO", "GELÖSCHT" } },

    // End Cutscene captions (gEndCutsceneStringsEn[0..7])
    { "Mario!", { "Mario!", "¡Mario!", "Mario!", "Mario!", "Mario!" } },
    { "The power of the Stars is restored to the castle...", {
        "O poder das Estrelas regressou ao castelo...",
        "El poder de las Estrellas volvió al castillo...",
        "Le pouvoir des Étoiles est revenu au château...",
        "Il potere delle Stelle è tornato al castello...",
        "Die Macht der Sterne ist ins Schloss zurückgekehrt..."
    } },
    { "...and it's all thanks to you!", {
        "...e é tudo graças a ti!",
        "...¡y todo gracias a ti!",
        "...et c'est entièrement grâce à toi!",
        "...ed è tutto merito tuo!",
        "...und das alles nur dank dir!"
    } },
    { "Thank you, Mario!", {
        "Obrigada, Mario!",
        "¡Gracias, Mario!",
        "Merci, Mario!",
        "Grazie, Mario!",
        "Danke, Mario!"
    } },
    { "We have to do something special for you...", {
        "Temos de fazer algo especial para ti...",
        "Tenemos que hacer algo especial para ti...",
        "Nous devons faire quelque chose de spécial...",
        "Dobbiamo fare qualcosa di speciale per te...",
        "Wir müssen etwas Besonderes für dich tun..."
    } },
    { "Listen, everybody,", {
        "Ouçam todos,",
        "Escuchad todos,",
        "Écoutez tous,",
        "Ascoltate tutti,",
        "Hört alle her,"
    } },
    { "let's bake a delicious cake...", {
        "vamos fazer um bolo delicioso...",
        "hagamos una tarta deliciosa...",
        "préparons un délicieux gâteau...",
        "prepariamo una torta deliziosa...",
        "backen wir einen leckeren Kuchen..."
    } },
    { "...for Mario...", { "...para o Mario...", "...para Mario...", "...pour Mario...", "...per Mario...", "...für Mario..." } },
    { "Mario?", { "Mario?", "¿Mario?", "Mario?", "Mario?", "Mario?" } },
};
