/** @file pc_texts.c
 *  @brief The words of the menu (pc_menu.c) in the language of the player: the setting `language` of [menu], or the computer's
 *
 *  Another language: a column here, its name in menu_languages (pc_config.c), and how its locale starts in column(). UTF-8; the
 *  letters are in pc_letters.c: made again by Compiler/COMMON/jo_pc_letters.py each time a text changes.
 */
#include <string.h>
#include "pc_internal.h"

enum { FRENCH, GERMAN, SPANISH, ITALIAN, PORTUGUESE, BRAZILIAN, JAPANESE, CHINESE, TRANSLATED };

static const struct { const char *english, *others[TRANSLATED]; } texts[] = {
    {"Picture", {"Image", "Bild", "Imagen", "Immagine", "Imagem", "Imagem", "画面", "画面"}},
    {"Players", {"Joueurs", "Spieler", "Jugadores", "Giocatori", "Jogadores", "Jogadores", "プレイヤー", "玩家"}},
    {"Game", {"Jeu", "Spiel", "Juego", "Gioco", "Jogo", "Jogo", "ゲーム", "游戏"}},
    {"Advanced settings", {"Réglages avancés", "Erweiterte Optionen", "Opciones avanzadas", "Opzioni avanzate", "Opções avançadas", "Opções avançadas", "詳細設定", "高级设置"}},
    {"Pause", {"Pause", "Pause", "Pausa", "Pausa", "Pausa", "Pausa", "ポーズ", "暂停"}},
    {"Resume", {"Reprendre", "Fortsetzen", "Reanudar", "Riprendi", "Retomar", "Retomar", "つづける", "继续"}},
    {"Save", {"Sauvegarder", "Speichern", "Guardar", "Salva", "Gravar", "Salvar", "セーブ", "存档"}},
    {"Load", {"Charger", "Laden", "Cargar", "Carica", "Carregar", "Carregar", "ロード", "读档"}},
    {"Options", {"Options", "Optionen", "Opciones", "Opzioni", "Opções", "Opções", "設定", "选项"}},
    {"Quit", {"Quitter", "Beenden", "Salir", "Esci", "Sair", "Sair", "終了", "退出"}},
    {"Quality", {"Qualité", "Qualität", "Calidad", "Qualità", "Qualidade", "Qualidade", "画質", "画质"}},
    {"Low", {"Faible", "Niedrig", "Baja", "Bassa", "Baixa", "Baixa", "低", "低"}},
    {"Medium", {"Moyenne", "Mittel", "Media", "Media", "Média", "Média", "中", "中"}},
    {"High", {"Élevée", "Hoch", "Alta", "Alta", "Alta", "Alta", "高", "高"}},
    {"Ultra", {"Ultra", "Ultra", "Ultra", "Ultra", "Ultra", "Ultra", "最高", "最高"}},
    {"Custom", {"Personnalisée", "Eigene", "Personalizada", "Personalizzata", "Personalizada", "Personalizada", "カスタム", "自定义"}},
    {"Retro look", {"Style rétro", "Retro-Look", "Estilo retro", "Stile retrò", "Estilo retro", "Estilo retrô", "レトロ風", "复古风格"}},
    {"Controls", {"Commandes", "Steuerung", "Controles", "Comandi", "Comandos", "Controles", "操作", "控制"}},
    {"Sound", {"Son", "Ton", "Sonido", "Audio", "Som", "Som", "サウンド", "声音"}},
    {"options", {"options", "Optionen", "opciones", "opzioni", "opções", "opções", "設定", "选项"}},
    {"Back", {"Retour", "Zurück", "Volver", "Indietro", "Voltar", "Voltar", "もどる", "返回"}},
    {"Yes", {"Oui", "Ja", "Sí", "Sì", "Sim", "Sim", "はい", "是"}},
    {"No", {"Non", "Nein", "No", "No", "Não", "Não", "いいえ", "否"}},
    {"Off", {"Non", "Aus", "No", "No", "Não", "Não", "なし", "关"}},
    {"hold ", {"maintenir ", "halten: ", "mantener ", "tieni ", "manter ", "segurar ", "長押し ", "按住 "}},
    {"or", {"ou", "oder", "o", "o", "ou", "ou", "か", "或"}},
    {"Automatic", {"Automatique", "Automatisch", "Automático", "Automatico", "Automático", "Automático", "自動", "自动"}},
    /* The controls */
    {"Device", {"Appareil", "Gerät", "Dispositivo", "Dispositivo", "Dispositivo", "Dispositivo", "使う機器", "设备"}},
    {"The keyboard", {"Le clavier", "Die Tastatur", "El teclado", "La tastiera", "O teclado", "O teclado", "キーボード", "键盘"}},
    {"Up", {"Haut", "Hoch", "Arriba", "Su", "Cima", "Cima", "上", "上"}},
    {"Down", {"Bas", "Runter", "Abajo", "Giù", "Baixo", "Baixo", "下", "下"}},
    {"Left", {"Gauche", "Links", "Izquierda", "Sinistra", "Esquerda", "Esquerda", "左", "左"}},
    {"Right", {"Droite", "Rechts", "Derecha", "Destra", "Direita", "Direita", "右", "右"}},
    {"This menu", {"Ce menu", "Dieses Menü", "Este menú", "Questo menu", "Este menu", "Este menu", "このメニュー", "本菜单"}},
    {"Press it now...", {"Appuie dessus...", "Jetzt drücken...", "Púlsalo ahora...", "Premilo ora...", "Carregue agora...", "Aperte agora...", "いま押してください", "请立即按下"}},
    {"Stick as a D-pad", {"Stick en croix", "Stick als Kreuz", "Stick como cruceta", "Stick come croce", "Stick como cruz", "Analógico como cruz", "スティックを十字に", "摇杆作方向键"}},
    {"Dead zone", {"Zone morte", "Tote Zone", "Zona muerta", "Zona morta", "Zona morta", "Zona morta", "遊び", "死区"}},
    {"Rumble", {"Vibrations", "Vibration", "Vibración", "Vibrazione", "Vibração", "Vibração", "振動", "振动"}},
    {"As at first", {"Comme au départ", "Wie am Anfang", "Como al principio", "Come all'inizio", "Como no início", "Como no início", "初期設定にもどす", "恢复初始设置"}},
    {"ESCAPE", {"ÉCHAP", "ESC", "ESC", "ESC", "ESC", "ESC", "ESC", "ESC"}},
    {"RETURN", {"ENTRÉE", "ENTER", "INTRO", "INVIO", "ENTER", "ENTER", "ENTER", "ENTER"}},
    {"SPACE", {"ESPACE", "LEERTASTE", "ESPACIO", "SPAZIO", "ESPAÇO", "ESPAÇO", "スペース", "空格"}},
    /* The Saturn */
    {"Port", {"Port", "Port", "Puerto", "Porta", "Porta", "Porta", "端子", "接口"}},
    {"Slot", {"Prise", "Buchse", "Toma", "Presa", "Entrada", "Entrada", "差込口", "插槽"}},
    {"Nothing", {"Rien", "Nichts", "Nada", "Niente", "Nada", "Nada", "なし", "无"}},
    {"Control pad", {"Manette", "Control Pad", "Mando", "Joypad", "Comando", "Controle", "コントロールパッド", "手柄"}},
    {"3D pad (analog)", {"Manette 3D (stick)", "3D-Pad (analog)", "Mando 3D (stick)", "Pad 3D (stick)", "Comando 3D (stick)", "Controle 3D", "マルチコントローラー", "3D手柄"}},
    {"Mission stick", {"Mission Stick", "Mission Stick", "Mission Stick", "Mission Stick", "Mission Stick", "Mission Stick", "ミッションスティック", "飞行摇杆"}},
    {"Racing wheel", {"Volant", "Lenkrad", "Volante", "Volante", "Volante", "Volante", "レーシングハンドル", "方向盘"}},
    {"Mouse", {"Souris", "Maus", "Ratón", "Mouse", "Rato", "Mouse", "マウス", "鼠标"}},
    {"Shuttle mouse", {"Souris Shuttle", "Shuttle-Maus", "Ratón Shuttle", "Mouse Shuttle", "Rato Shuttle", "Mouse Shuttle", "シャトルマウス", "Shuttle鼠标"}},
    {"Keyboard", {"Clavier", "Tastatur", "Teclado", "Tastiera", "Teclado", "Teclado", "キーボード", "键盘"}},
    {"Light gun", {"Pistolet", "Lichtpistole", "Pistola", "Pistola", "Pistola", "Pistola", "バーチャガン", "光枪"}},
    {"mouse", {"souris", "Maus", "ratón", "mouse", "rato", "mouse", "マウス", "鼠标"}},
    {"keyboard", {"clavier", "Tastatur", "teclado", "tastiera", "teclado", "teclado", "キーボード", "键盘"}},
    {"gamepad", {"manette", "Gamepad", "mando", "gamepad", "comando", "controle", "ゲームパッド", "游戏手柄"}},
    {"Game language", {"Langue du jeu", "Spielsprache", "Idioma del juego", "Lingua del gioco", "Idioma do jogo", "Idioma do jogo", "ゲームの言語", "游戏语言"}},
    {"The computer's", {"Celle du PC", "Wie der PC", "El del PC", "Quella del PC", "O do PC", "O do PC", "パソコンと同じ", "与电脑相同"}},
    /* The picture, the sound, the menu */
    {"Full screen", {"Plein écran", "Vollbild", "Pantalla completa", "Schermo intero", "Ecrã inteiro", "Tela cheia", "フルスクリーン", "全屏"}},
    {"Resolution", {"Résolution", "Auflösung", "Resolución", "Risoluzione", "Resolução", "Resolução", "解像度", "分辨率"}},
    {"Anti-aliasing", {"Anticrénelage", "Kantenglättung", "Antialiasing", "Antialiasing", "Antialiasing", "Antisserrilhado", "アンチエイリアス", "抗锯齿"}},
    {"Screen", {"Écran", "Bildschirm", "Pantalla", "Schermo", "Ecrã", "Tela", "画面", "画面"}},
    {"Sharp", {"Net", "Scharf", "Nítida", "Nitido", "Nítido", "Nítida", "くっきり", "清晰"}},
    {"Smooth", {"Lissé", "Weich", "Suavizada", "Morbido", "Suave", "Suave", "なめらか", "柔和"}},
    {"Scanlines (TV)", {"Lignes (télé)", "Zeilen (TV)", "Líneas (tele)", "Righe (TV)", "Linhas (TV)", "Linhas (TV)", "走査線", "扫描线"}},
    {"Curved TV", {"Télé bombée", "Röhren-TV", "Tele curva", "TV curva", "TV curva", "TV curva", "ブラウン管", "显像管电视"}},
    {"Transparency", {"Transparence", "Transparenz", "Transparencia", "Trasparenza", "Transparência", "Transparência", "半透明", "半透明"}},
    {"Smooth shades", {"Dégradés lissés", "Weiche Verläufe", "Degradados suaves", "Sfumature morbide", "Gradientes suaves", "Gradientes suaves", "なめらかな階調", "平滑渐变"}},
    {"Precise 3D", {"3D précise", "Präzises 3D", "3D precisa", "3D precisa", "3D precisa", "3D preciso", "高精度3D", "高精度3D"}},
    {"Smooth textures", {"Textures lissées", "Weiche Texturen", "Texturas suaves", "Texture morbide", "Texturas suaves", "Texturas suaves", "なめらかな質感", "平滑贴图"}},
    {"Smooth motion", {"Mouvements fluides", "Flüssige Bewegung", "Movimiento fluido", "Movimenti fluidi", "Movimento fluido", "Movimento fluido", "なめらかな動き", "流畅动作"}},
    {"Wide screen", {"Écran large", "Breitbild", "Pantalla ancha", "Schermo largo", "Ecrã largo", "Tela larga", "ワイド画面", "宽屏"}},
    {"Soft shadows", {"Ombres douces", "Weiche Schatten", "Sombras suaves", "Ombre morbide", "Sombras suaves", "Sombras suaves", "やわらかい影", "柔和阴影"}},
    {"Light halos", {"Halos de lumière", "Lichthöfe", "Halos de luz", "Aloni di luce", "Halos de luz", "Halos de luz", "光のにじみ", "光晕"}},
    {"Lights and shadows", {"Lumières et ombres", "Licht und Schatten", "Luces y sombras", "Luci e ombre", "Luzes e sombras", "Luzes e sombras", "光と影", "光照与阴影"}},
    {"Sunlight", {"Lumière du soleil", "Sonnenlicht", "Luz del sol", "Luce del sole", "Luz do sol", "Luz do sol", "太陽の光", "阳光"}},
    {"Smooth reflections", {"Reflets lisses", "Glatte Spiegelungen", "Reflejos suaves", "Riflessi lisci", "Reflexos suaves", "Reflexos suaves", "なめらかな反射", "平滑反射"}},
    {"Haze and rays", {"Brume et rayons", "Dunst und Strahlen", "Bruma y rayos", "Foschia e raggi", "Névoa e raios", "Névoa e raios", "かすみと光の線", "薄雾与光线"}},
    {"Real water", {"Eau réaliste", "Echtes Wasser", "Agua realista", "Acqua realistica", "Água realista", "Água realista", "きれいな水", "自然水面"}},
    {"Detailed textures", {"Textures détaillées", "Detaillierte Texturen", "Texturas detalladas", "Texture dettagliate", "Texturas detalhadas", "Texturas detalhadas", "詳細な質感", "精细贴图"}},
    {"Fine 2D pictures", {"Images 2D fines", "Feine 2D-Bilder", "Imágenes 2D finas", "Immagini 2D fini", "Imagens 2D finas", "Imagens 2D finas", "なめらかな2D画面", "精细2D画面"}},
    {"Smooth text", {"Texte lissé", "Glatter Text", "Texto suave", "Testo liscio", "Texto suave", "Texto suave", "文字をなめらかに", "文字平滑"}},
    {"Vertical sync", {"Synchro verticale", "V-Sync", "V-Sync", "V-Sync", "V-Sync", "V-Sync", "垂直同期", "垂直同步"}},
    {"Light anti-aliasing", {"Anticrénelage léger", "Leichte Glättung", "Antialiasing ligero", "Antialiasing leggero", "Antialiasing leve", "Antisserrilhado leve", "軽いアンチエイリアス", "轻量抗锯齿"}},
    {"Wireframe", {"Fil de fer", "Drahtgitter", "Malla de alambre", "Wireframe", "Malha de arame", "Aramado", "ワイヤーフレーム", "线框模式"}},
    {"Sharp details", {"Détails nets", "Scharfe Details", "Detalles nítidos", "Dettagli nitidi", "Detalhes nítidos", "Detalhes nítidos", "細部をくっきり", "细节锐化"}},
    {"Colors", {"Couleurs", "Farben", "Colores", "Colori", "Cores", "Cores", "色あい", "色彩"}},
    {"Natural", {"Naturelles", "Natürlich", "Naturales", "Naturali", "Naturais", "Naturais", "標準", "自然"}},
    {"Vivid", {"Vives", "Kräftig", "Vivos", "Vivaci", "Vivas", "Vivas", "あざやか", "鲜艳"}},
    {"Warm", {"Chaudes", "Warm", "Cálidos", "Caldi", "Quentes", "Quentes", "暖かい", "暖色"}},
    {"Film", {"Cinéma", "Kino", "Cine", "Cinema", "Cinema", "Cinema", "映画風", "电影"}},
    {"Draw distance", {"Distance de vue", "Sichtweite", "Distancia visual", "Distanza visiva", "Distância visual", "Distância visual", "描画距離", "可视距离"}},
    {"Detailed models", {"Modèles détaillés", "Detailmodelle", "Modelos detallados", "Modelli dettagliati", "Modelos detalhados", "Modelos detalhados", "詳細モデル", "精细模型"}},
    {"Rendering", {"Rendu", "Rendering", "Renderizado", "Rendering", "Renderização", "Renderização", "描画方式", "渲染方式"}},
    {"Volume", {"Volume", "Lautstärke", "Volumen", "Volume", "Volume", "Volume", "音量", "音量"}},
    {"Menu language", {"Langue du menu", "Menüsprache", "Idioma del menú", "Lingua del menu", "Idioma do menu", "Idioma do menu", "メニューの言語", "菜单语言"}},
    {"Key shown at start", {"Touche au démarrage", "Taste beim Start", "Tecla al empezar", "Tasto all'avvio", "Tecla no arranque", "Tecla ao iniciar", "開始時にキーを表示", "启动时显示按键"}},
    {"Pause when away", {"Pause hors de la fenêtre", "Pause im Hintergrund", "Pausa al cambiar de ventana", "Pausa fuori dalla finestra", "Pausa fora da janela", "Pausa fora da janela", "他の画面でポーズ", "切换窗口时暂停"}},
    {"Menu effects", {"Effets du menu", "Menüeffekte", "Efectos del menú", "Effetti del menu", "Efeitos do menu", "Efeitos do menu", "メニューの効果", "菜单特效"}},
    /* Said over the game */
    {"Paused", {"En pause", "Pause", "En pausa", "In pausa", "Em pausa", "Pausado", "ポーズ中", "已暂停"}},
    {"Game saved", {"Partie enregistrée", "Spiel gespeichert", "Partida guardada", "Partita salvata", "Jogo gravado", "Jogo salvo", "セーブしました", "已存档"}},
    {"Game loaded", {"Partie rechargée", "Spiel geladen", "Partida cargada", "Partita caricata", "Jogo carregado", "Jogo carregado", "ロードしました", "已读档"}},
    {"Nothing saved yet", {"Aucune sauvegarde rapide", "Noch nichts gespeichert", "Nada guardado todavía", "Nessun salvataggio", "Nada gravado ainda", "Nada salvo ainda", "セーブがありません", "没有存档"}},
    {"Could not save", {"Sauvegarde impossible", "Speichern nicht möglich", "No se pudo guardar", "Impossibile salvare", "Não foi possível gravar", "Não foi possível salvar", "セーブできません", "无法存档"}},
    {"Saved by another version", {"Sauvegarde d'une autre version du jeu", "Von einer anderen Version gespeichert", "Guardado por otra versión", "Salvato da un'altra versione", "Gravado por outra versão", "Salvo por outra versão", "別のバージョンのセーブです", "其他版本的存档"}},
    {"Not possible right now", {"Impossible pour le moment", "Gerade nicht möglich", "Ahora no es posible", "Ora non è possibile", "Agora não é possível", "Agora não é possível", "いまはできません", "现在无法进行"}},
    {"No screenshot: the file can't be written", {"Capture impossible : le fichier ne peut pas être écrit", "Kein Bildschirmfoto: Datei nicht schreibbar", "Sin captura: no se puede escribir el archivo", "Nessuna cattura: impossibile scrivere il file", "Sem captura: não é possível escrever o ficheiro", "Sem captura: não é possível gravar o arquivo", "撮影できません", "无法保存截图"}},
    /* The line at the bottom */
    {"Screenshot", {"Capture d'écran", "Bildschirmfoto", "Captura de pantalla", "Cattura schermo", "Captura de ecrã", "Captura de tela", "スクリーンショット", "截图"}},
    {"Seen once the game goes on", {"Visible quand le jeu reprend", "Sichtbar, wenn das Spiel weitergeht", "Se ve al seguir el juego", "Si vede quando il gioco riprende", "Visível quando o jogo continuar", "Visível quando o jogo continuar", "ゲーム再開後に反映", "继续游戏后生效"}},
    {"Enter, then press the new one", {"Entrée, puis appuie sur la nouvelle", "Enter, dann die neue drücken", "Intro, luego pulsa la nueva", "Invio, poi premi quello nuovo", "Enter, depois carregue na nova", "Enter, depois aperte o novo", "Enterのあと新しいキーを押す", "按Enter后再按新按键"}},
    {"Left, right: what it is. Enter: who has it", {"Gauche, droite : l'appareil. Entrée : le joueur", "Links, rechts: was. Enter: wer", "Izquierda, derecha: qué. Intro: quién", "Sinistra, destra: cosa. Invio: chi", "Esquerda, direita: o quê. Enter: quem", "Esquerda, direita: o quê. Enter: quem", "左右:種類 Enter:使う人", "左右:类型 Enter:使用者"}},
    {"Left, right: change it", {"Gauche, droite : changer", "Links, rechts: ändern", "Izquierda, derecha: cambiar", "Sinistra, destra: cambia", "Esquerda, direita: mudar", "Esquerda, direita: mudar", "左右で変更", "左右键更改"}},
};

/* pc_set.menu_language: automatic, english, then the columns. A computer in another language: English */
static int              column(void)
{
    static const struct { char start[6]; signed char column; } known[] = {     // (the first one that fits)
        {"fr", FRENCH}, {"de", GERMAN}, {"es", SPANISH}, {"it", ITALIAN}, {"pt_BR", BRAZILIAN}, {"pt", PORTUGUESE}, {"ja", JAPANESE}, {"zh", CHINESE}};
    const char * const  of_computer = pc_window_locale();

    if (pc_set.menu_language > 0)
        return pc_set.menu_language - 2;
    for (size_t i = 0; i < sizeof(known) / sizeof(known[0]); ++i)
        if (strncmp(of_computer, known[i].start, strlen(known[i].start)) == 0)
            return known[i].column;
    return -1;
}

static int              of_menu(void)
{
    static int          now = -1, asked = -1;

    if (asked != pc_set.menu_language)      // (the computer's: looked at once)
        now = column();
    asked = pc_set.menu_language;
    return now;
}

_Bool                   pc_text_is_chinese(void) { return of_menu() == CHINESE; }

const char              *pc_text(const char *english)
{
    const int           now = of_menu();

    for (size_t i = 0; now >= 0 && i < sizeof(texts) / sizeof(texts[0]); ++i)
        if (strcmp(texts[i].english, english) == 0)
            return texts[i].others[now];
    return english;
}
