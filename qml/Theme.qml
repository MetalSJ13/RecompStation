import QtQuick

QtObject {
    readonly property string selectedTheme: window.pendingThemeName
    readonly property bool light: settingsManager.themeMode === "light"
    readonly property real fontScale: settingsManager.fontSize === "small" ? 0.9
        : settingsManager.fontSize === "large" ? 1.2 : 1.0

    // A theme is Mode + Accent (user, 2026-12-30): it sets the stage. Dark
    // comes first; each accent gives Dark its own mood, tinting backgrounds,
    // panels and controls as well as focus, selection and main buttons.
    // Light mode (lightPalettes) shares one light base. The ids predate the accent
    // names (electric-blue is Cobalt Tide, aurora Emerald Pulse, carbon
    // Crimson Spark), so saved choices carry over unchanged.
    // Settings > Appearance lists `presets` in order.
    // Text tokens meet WCAG AA (4.5:1) where they are used: textMuted on
    // raised panels and controls, the accent as text on cards (2026-11-24).
    // textSubtle is only for disabled controls, which WCAG exempts.
    readonly property var palettes: ({
        "electric-blue": {
            backgroundTop: "#172b40", windowBackground: "#101722", backgroundBottom: "#0b111b",
            sidebarBackground: "#172231", surface: "#202e40", elevatedSurface: "#293b51",
            controlBackground: "#30445d", controlHover: "#3b526d", divider: "#34465c",
            accent: "#55a8f5", accentHover: "#7bbcff", accentPressed: "#378bd8", accentText: "#0b111b",
            textSecondary: "#b5bbcd", textMuted: "#a8afc1", textSubtle: "#777f95"
        },
        "midnight-violet": {
            backgroundTop: "#171a2a", windowBackground: "#11131b", backgroundBottom: "#0d0f17",
            sidebarBackground: "#191c27", surface: "#222635", elevatedSurface: "#2a3042",
            controlBackground: "#30374b", controlHover: "#3b435a", divider: "#343b50",
            accent: "#968cec", accentHover: "#aca4f2", accentPressed: "#8174e8", accentText: "#0d0f17",
            textSecondary: "#b5bbcd", textMuted: "#97a0b5", textSubtle: "#777f95"
        },
        // Emerald Pulse: night green with a bright pulse (was Aurora's mint).
        "aurora": {
            backgroundTop: "#123024", windowBackground: "#0c1a14", backgroundBottom: "#08120e",
            sidebarBackground: "#11251c", surface: "#173226", elevatedSurface: "#1f3c2f",
            controlBackground: "#27493a", controlHover: "#305644", divider: "#2b4a3c",
            accent: "#4cd68a", accentHover: "#7be6a8", accentPressed: "#2fb86e", accentText: "#06200f",
            textSecondary: "#b2c6bb", textMuted: "#9fb5a9", textSubtle: "#6f8879"
        },
        "carbon": {
            backgroundTop: "#1c1d21", windowBackground: "#111214", backgroundBottom: "#0a0a0c",
            sidebarBackground: "#18191c", surface: "#212328", elevatedSurface: "#2a2d33",
            controlBackground: "#33363d", controlHover: "#3e424a", divider: "#373a41",
            accent: "#ff5c6c", accentHover: "#ff8592", accentPressed: "#e0404f", accentText: "#1a0a0c",
            textSecondary: "#bdbfc6", textMuted: "#9c9ea7", textSubtle: "#787a83"
        },
        "amber-glow": {
            backgroundTop: "#2a2112", windowBackground: "#17130c", backgroundBottom: "#100d08",
            sidebarBackground: "#221b10", surface: "#2c2416", elevatedSurface: "#362c1b",
            controlBackground: "#433722", controlHover: "#504229", divider: "#463a25",
            accent: "#f2b544", accentHover: "#f7c86e", accentPressed: "#d99a26", accentText: "#1d1404",
            textSecondary: "#c8bfae", textMuted: "#b0a690", textSubtle: "#857b66"
        },
        "sakura-bloom": {
            backgroundTop: "#2c1724", windowBackground: "#181017", backgroundBottom: "#100a0f",
            sidebarBackground: "#22141d", surface: "#2d1b27", elevatedSurface: "#382230",
            controlBackground: "#452a3b", controlHover: "#523246", divider: "#48303f",
            accent: "#f27cb8", accentHover: "#f69ccb", accentPressed: "#e05ca0", accentText: "#22081a",
            textSecondary: "#c9b5c1", textMuted: "#b09aa8", textSubtle: "#86707e"
        }
    })
    readonly property var presets: [
        { id: "electric-blue", title: "Cobalt Tide", description: "Cool layered blues · the default" },
        { id: "midnight-violet", title: "Midnight Violet", description: "Deep ink with violet highlights" },
        { id: "aurora", title: "Emerald Pulse", description: "Night green with a bright pulse" },
        { id: "carbon", title: "Crimson Spark", description: "Graphite with a red spark" },
        { id: "amber-glow", title: "Amber Glow", description: "Warm dusk, golden accent" },
        { id: "sakura-bloom", title: "Sakura Bloom", description: "Plum night, blossom pink" }
    ]
    // Light mode (mockups Themes-Accents-Light and Themes-Light-Library,
    // user 2026-12-31). Like Dark, each accent sets its own mood: the page,
    // panels, controls and outlines are tinted toward it (a shared base made
    // the accents hard to tell apart). Each accent is deepened so white text
    // on it and the accent used as text keep 4.5:1 or better, and the muted
    // text keeps 4.5:1 on the tinted controls.
    readonly property var lightPalettes: ({
        "electric-blue": {
            backgroundTop: "#cdddf0", windowBackground: "#e7eef7", backgroundBottom: "#dde7f2",
            sidebarBackground: "#f7fafd", surface: "#f8fbfd", elevatedSurface: "#ffffff",
            controlBackground: "#d0dcec", controlHover: "#bfd0e4", divider: "#bdcde0",
            accent: "#1f6fc5", accentHover: "#1b62ad", accentPressed: "#185496", accentText: "#ffffff",
            textSecondary: "#3f4859", textMuted: "#4a5466", textSubtle: "#8a93a4"
        },
        "midnight-violet": {
            backgroundTop: "#d7d8f2", windowBackground: "#ebecf8", backgroundBottom: "#e3e4f3",
            sidebarBackground: "#f9f9fd", surface: "#fafafe", elevatedSurface: "#ffffff",
            controlBackground: "#d7d9ed", controlHover: "#c8cbe6", divider: "#c5c9e2",
            accent: "#5f4fd1", accentHover: "#5446b8", accentPressed: "#483c9f", accentText: "#ffffff",
            textSecondary: "#3f4859", textMuted: "#4a5466", textSubtle: "#8a93a4"
        },
        "aurora": {
            backgroundTop: "#cbdfdb", windowBackground: "#e6efef", backgroundBottom: "#dce7e8",
            sidebarBackground: "#f7faf8", surface: "#f8fbf9", elevatedSurface: "#ffffff",
            controlBackground: "#cfdede", controlHover: "#bdd2d1", divider: "#bcced1",
            accent: "#137a45", accentHover: "#116b3d", accentPressed: "#0e5d34", accentText: "#ffffff",
            textSecondary: "#3f4859", textMuted: "#4a5466", textSubtle: "#8a93a4"
        },
        "carbon": {
            backgroundTop: "#e7d2da", windowBackground: "#f1eaef", backgroundBottom: "#ebe1e7",
            sidebarBackground: "#fdf8f8", surface: "#fdf9f9", elevatedSurface: "#ffffff",
            controlBackground: "#e2d5dd", controlHover: "#d8c6d0", divider: "#d1c5d0",
            accent: "#c42a3b", accentHover: "#ac2534", accentPressed: "#95202d", accentText: "#ffffff",
            textSecondary: "#3f4859", textMuted: "#4a5466", textSubtle: "#8a93a4"
        },
        "amber-glow": {
            backgroundTop: "#dfd9d0", windowBackground: "#eeeceb", backgroundBottom: "#e6e4e2",
            sidebarBackground: "#fbf9f6", surface: "#fcfaf7", elevatedSurface: "#ffffff",
            controlBackground: "#dcdad6", controlHover: "#d0ccc7", divider: "#cbcac9",
            accent: "#8f5400", accentHover: "#7e4a00", accentPressed: "#6d4000", accentText: "#ffffff",
            textSecondary: "#3f4859", textMuted: "#4a5466", textSubtle: "#8a93a4"
        },
        "sakura-bloom": {
            backgroundTop: "#e4d3e1", windowBackground: "#f0eaf1", backgroundBottom: "#e9e1eb",
            sidebarBackground: "#fcf8fa", surface: "#fdf9fb", elevatedSurface: "#ffffff",
            controlBackground: "#e0d5e2", controlHover: "#d4c6d7", divider: "#cec5d5",
            accent: "#ad2f6a", accentHover: "#98295d", accentPressed: "#832451", accentText: "#ffffff",
            textSecondary: "#3f4859", textMuted: "#4a5466", textSubtle: "#8a93a4"
        }
    })
    // The cover's edge rim on Game Details: a white hairline and top
    // highlight with a dark shadow in Dark; a dark hairline and a soft shadow
    // in Light, so both kinds of cover keep an edge in both modes.
    readonly property color coverRim: light ? Qt.rgba(0.07, 0.09, 0.14, 0.16) : Qt.rgba(1, 1, 1, 0.22)
    readonly property color coverHighlight: light ? Qt.rgba(1, 1, 1, 0.6) : Qt.rgba(1, 1, 1, 0.18)
    readonly property color coverShadow: light ? Qt.rgba(0.07, 0.09, 0.14, 0.2) : Qt.rgba(0, 0, 0, 0.55)
    readonly property var activePalettes: light ? lightPalettes : palettes
    readonly property var colors: activePalettes[selectedTheme] || activePalettes["electric-blue"]
    // A theme's colours in the current mode, with its main text colour, for
    // the theme tiles and the Appearance preview.
    function paletteFor(themeId) {
        const base = activePalettes[themeId] || activePalettes["electric-blue"]
        return Object.assign({ textPrimary: textPrimary }, base)
    }

    readonly property color backgroundTop: colors.backgroundTop
    readonly property color windowBackground: colors.windowBackground
    readonly property color backgroundBottom: colors.backgroundBottom

    readonly property color sidebarBackground: colors.sidebarBackground
    readonly property color surface: colors.surface
    readonly property color elevatedSurface: colors.elevatedSurface
    readonly property color controlBackground: colors.controlBackground
    readonly property color controlHover: colors.controlHover
    readonly property color divider: colors.divider

    readonly property color accent: colors.accent
    readonly property color accentHover: colors.accentHover
    readonly property color accentPressed: colors.accentPressed
    // Text drawn on top of the accent color (primary buttons, selected pills).
    readonly property color accentText: colors.accentText

    readonly property color textPrimary: light ? "#121823" : "#f4f5fb"
    readonly property color textSecondary: colors.textSecondary
    readonly property color textMuted: colors.textMuted
    readonly property color textSubtle: colors.textSubtle

    readonly property color success: light ? "#1f7a4d" : "#8bd6ad"
    readonly property color warning: light ? "#8a5a00" : "#e8c27f"
    readonly property color warningText: light ? "#7a4f00" : "#f3d59b"
    readonly property color warningSurface: light ? "#fbecc8" : "#5b4525"
    readonly property color neutralStatusSurface: light ? "#e3e7ee" : "#3b3d4c"
    readonly property color error: light ? "#b3261e" : "#ee929b"

    // Artwork overlays use the active theme's base tone instead of a fixed
    // violet-black tint, keeping cover treatments consistent across themes.
    readonly property color artworkOverlay: Qt.rgba(
        windowBackground.r, windowBackground.g, windowBackground.b, 0.6)

    readonly property int radiusSmall: 6
    readonly property int radiusCard: 12
    readonly property int radiusLarge: 16
}