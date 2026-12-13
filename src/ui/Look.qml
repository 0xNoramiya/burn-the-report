// SPDX-License-Identifier: MIT
// The reading-room palette: low luminance in the dark theme, so the images stay the brightest thing
// on screen, with contrast that meets WCAG AA for text. A light theme for daylight rooms.
pragma Singleton
import QtQuick

QtObject {
    property bool dark: true

    readonly property color bg: dark ? "#0B0D10" : "#F2F3F5"
    readonly property color panel: dark ? "#111419" : "#FFFFFF"
    readonly property color raised: dark ? "#181C22" : "#FFFFFF"
    readonly property color raisedHover: dark ? "#1E232A" : "#F5F7FA"
    readonly property color sunk: dark ? "#0D1013" : "#E9EBEE"
    readonly property color border: dark ? "#252B33" : "#D9DCE1"
    readonly property color borderStrong: dark ? "#353D47" : "#BEC4CC"
    readonly property color text: dark ? "#E6E8EB" : "#15181C"
    readonly property color textSecondary: dark ? "#A0A8B2" : "#525B66"
    readonly property color textTertiary: dark ? "#717A85" : "#7D8691"
    readonly property color accent: dark ? "#6CB6E8" : "#0B65A3"
    readonly property color accentText: dark ? "#08131C" : "#FFFFFF"
    readonly property color verified: dark ? "#52C48D" : "#1B7F50"
    readonly property color failed: dark ? "#F0646A" : "#BE2F37"
    readonly property color failedBg: dark ? "#2A1517" : "#FCE9EA"
    readonly property color checking: dark ? "#E3B04F" : "#94600A"
    readonly property color active: dark ? "#1C2D3D" : "#DCEBF8"
    readonly property color pulse: dark ? "#2F5574" : "#B7D6F2"
    readonly property color unmapped: dark ? "#3A2C12" : "#FFF0D2"
    readonly property color redaction: dark ? "#3B2F55" : "#E6DDF8"
    readonly property color viewerBg: "#000000"
    readonly property color overlayText: "#E8EAED"
    readonly property color scrim: dark ? "#B3000000" : "#80000000"

    readonly property int radius: 8
    readonly property int radiusSmall: 5
    readonly property int fontSmall: 11
    readonly property int fontBody: 13
    readonly property int fontTitle: 14
    readonly property int fontHeading: 17
    readonly property string sans: "IBM Plex Sans"   // bundled, see fonts/
    readonly property string mono: "IBM Plex Mono"
    readonly property int fast: 140
    readonly property int medium: 220
}
