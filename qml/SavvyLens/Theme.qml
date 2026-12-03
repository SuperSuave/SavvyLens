
pragma Singleton

import QtQuick 2.15

QtObject {
    // -------------------------------------------------------------------------
    // Foundation
    // -------------------------------------------------------------------------
    // Main application canvas and layered dark telemetry surfaces.
    readonly property color background: "#0B121B"
    readonly property color surface: "#101924"
    readonly property color surfaceRaised: "#141F2E"
    readonly property color surfaceInset: "#0E1722"
    readonly property color surfaceOverlay: "#172331"
    readonly property color tooltipSurface: "#141F2E"
    readonly property color popoverSurface: "#141F2E"
    readonly property color chrome: "#060A10"
    readonly property color chromeRaised: "#080D14"

    // -------------------------------------------------------------------------
    // Borders, dividers, and graph structure
    // -------------------------------------------------------------------------
    readonly property color border: "#182432"
    readonly property color borderStrong: "#26384C"
    readonly property color divider: "#182432"
    readonly property color grid: "#152232"
    readonly property color tooltipBorder: "#2A3A50"

    // -------------------------------------------------------------------------
    // Typography
    // -------------------------------------------------------------------------
    readonly property color textPrimary: "#FFFFFF"
    readonly property color textMuted: "#8A99AD"
    readonly property color textFaint: "#4A5A6E"
    readonly property color textDisabled: "#526277"
    readonly property color textInverse: "#060A10"

    // -------------------------------------------------------------------------
    // Primary interaction
    // -------------------------------------------------------------------------
    readonly property color accent: "#00D2FF"
    readonly property color accentMuted: "#008CB4"
    readonly property color accentSubtle: "#0C3B4A"
    readonly property color hover: "#0C3B4A"
    readonly property color pressed: "#082F3C"
    readonly property color focus: "#00E5FF"

    readonly property color selection: "#123B52"
    readonly property color selectionBorder: "#00D2FF"
    readonly property color selectionWarningSubtle: "#2D2312"

    readonly property color disabled: "#222E3C"
    readonly property color transparent: "transparent"
    readonly property color scrim: "#B0060A10"

    // -------------------------------------------------------------------------
    // Semantic status
    // -------------------------------------------------------------------------
    readonly property color success: "#39FF14"
    readonly property color successSubtle: "#113317"
    readonly property color successBorder: "#1F8A28"
    readonly property color successStrongBorder: "#39FF14"

    readonly property color warning: "#FFCC00"
    readonly property color warningSubtle: "#3B300E"
    readonly property color warningBorder: "#8A6513"

    readonly property color error: "#FF3B30"
    readonly property color errorSubtle: "#421715"
    readonly property color errorBorder: "#A52C26"

    readonly property color info: "#4DA3FF"
    readonly property color infoSubtle: "#102A44"
    readonly property color infoBorder: "#285A8F"

    readonly property color neutral: "#8A99AD"
    readonly property color neutralSubtle: "#172331"
    readonly property color neutralBorder: "#3A4B60"

    // -------------------------------------------------------------------------
    // Safety and operation state
    // -------------------------------------------------------------------------
    // These are intentionally distinct from telemetry series colors.
    readonly property color readOnly: "#40647A"
    readonly property color readOnlySubtle: "#102535"
    readonly property color readOnlyBorder: "#24506A"

    readonly property color armed: "#FF8C00"
    readonly property color armedSubtle: "#3B260E"
    readonly property color armedBorder: "#A8570A"

    readonly property color active: "#FFCC00"
    readonly property color activeSubtle: "#3B300E"
    readonly property color activeBorder: "#8A6513"

    readonly property color destructive: "#FF3B30"
    readonly property color destructiveSubtle: "#421715"
    readonly property color destructiveBorder: "#A52C26"

    // -------------------------------------------------------------------------
    // CAN bus identity
    // -------------------------------------------------------------------------
    // Bus identity should never imply application health or safety status.
    readonly property color busCan1: "#008CB4"
    readonly property color busCan1Subtle: "#0C2D3A"

    readonly property color busCan2: "#FF8C00"
    readonly property color busCan2Subtle: "#3B260E"

    readonly property color busCan3: "#1F8A28"
    readonly property color busCan3Subtle: "#123017"

    readonly property color busUnknown: "#4A5A6E"
    readonly property color busUnknownSubtle: "#172331"

    // -------------------------------------------------------------------------
    // Telemetry and chart series
    // -------------------------------------------------------------------------
    // Keep visualization identity separate from semantic UI-state meanings.
    readonly property color signalCyan: "#00D2FF"
    readonly property color signalCyanMuted: "#008CB4"
    readonly property color signalLime: "#39FF14"
    readonly property color signalOrange: "#FF8C00"
    readonly property color signalPurple: "#7B439E"
    readonly property color signalBlue: "#2A6BFF"
    readonly property color signalPink: "#D154EC"
    readonly property color signalMint: "#00F5A0"
    readonly property color signalCoral: "#FF6B6B"

    readonly property var chartSeries: [
    signalCyan,
    signalLime,
    signalOrange,
    signalBlue,
    signalPink,
    signalMint,
    signalPurple,
    signalCoral
    ]

    // -------------------------------------------------------------------------
    // Shared geometry and visual rhythm
    // -------------------------------------------------------------------------
    readonly property int spacingXSmall: 4
    readonly property int spacingSmall: 8
    readonly property int spacingMedium: 12
    readonly property int spacingLarge: 18
    readonly property int spacingXLarge: 24
    readonly property int spacingXXLarge: 32

    readonly property int radiusSmall: 3
    readonly property int radiusMedium: 6
    readonly property int radiusLarge: 10
    readonly property int radiusPill: 999

    readonly property int topBarHeight: 64
    readonly property int tabBarHeight: 44
    readonly property int navigationRailWidth: 180
    readonly property int inspectorWidth: 254

    // Studio shell scale. Keep legacy QML dimensions untouched while
    // Studio establishes the larger workspace proportions from the designs.
    readonly property real studioScale: 1.25

    readonly property int studioTopBarHeight: Math.round(64 * studioScale)
    readonly property int studioTabBarHeight: Math.round(44 * studioScale)
    readonly property int studioBottomBarHeight: Math.round(42 * studioScale)
    readonly property int studioNavigationRailWidth: Math.round(180 * studioScale)
    readonly property int studioInspectorWidth: Math.round(254 * studioScale)

    readonly property int studioSpacingSmall: Math.round(8 * studioScale)
    readonly property int studioSpacingMedium: Math.round(12 * studioScale)
    readonly property int studioSpacingLarge: Math.round(18 * studioScale)
    readonly property int studioSpacingXLarge: Math.round(24 * studioScale)

    readonly property int studioRadiusMedium: Math.round(6 * studioScale)
    readonly property int studioRadiusLarge: Math.round(10 * studioScale)

    readonly property int studioTextSmall: Math.round(11 * studioScale)
    readonly property int studioTextBody: Math.round(13 * studioScale)
    readonly property int studioTextSection: Math.round(15 * studioScale)
    readonly property int studioTextTitle: Math.round(19 * studioScale)
    readonly property int studioTextPageTitle: Math.round(28 * studioScale)

    // Keep shadows subtle in dense technical interfaces.
    readonly property color shadow: "#80000000"
    readonly property real shadowOpacity: 0.30
}