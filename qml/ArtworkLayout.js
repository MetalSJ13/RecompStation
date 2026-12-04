.pragma library

// Pure cover-frame calculations shared by GameArtwork.qml and its tests.

// Within this (relative) distance of its system's shape, a cover is cropped
// to the system's frame, which caps how much of it is trimmed (about 6% per
// edge). Further off (a Japanese or European box, a landscape scan), the
// frame keeps the system's shape all the same, so every card of a system
// lines up, and the whole cover is shown inside it (see showsWholeCover).
var platformRatioTolerance = 0.12

// Typical North American box-art shapes (width / height). Returns 0 for
// platforms without a defined shape so callers fall back to the image.
function platformAspectRatio(platformName) {
    switch (platformName) {
    case "GB":
    case "GBC":
    case "GBA": return 0.92
    // DS and 3DS cases are nearly square, and their cover scans differ
    // a lot from one source to the next: this shape is only for placeholders,
    // and covers keep their own (see keepsOwnShape).
    case "DS":
    case "3DS": return 0.9
    case "SNES":
    case "N64": return 7 / 5
    case "PS1": return 1
    case "GameCube":
    case "Wii":
    case "Wii U":
    case "PS2":
    case "Xbox":
    case "Xbox 360": return 5 / 7
    default: return 0
    }
}

// mode: "measured" follows the image; "platform" follows the platform shape
// (DS and 3DS: the image). measuredRatio is 0 when no image is loaded.
// viewportRatio is the final fallback.
// Systems whose covers are shown whole at their own shape, never cropped
// to the system's frame: their scans vary too much to crop safely.
function keepsOwnShape(platformName) {
    return platformName === "DS" || platformName === "3DS"
}

function frameAspectRatio(mode, platformName, measuredRatio, viewportRatio) {
    if (mode === "platform" && keepsOwnShape(platformName) && measuredRatio > 0)
        return measuredRatio
    if (mode === "platform") {
        var expected = platformAspectRatio(platformName)
        if (expected > 0)
            return expected
    }
    return measuredRatio > 0 ? measuredRatio : viewportRatio
}

// Whether a cover is shown whole inside its system's frame (fitted, over a
// blurred copy of itself) instead of cropped to it: its shape is clearly not
// the system's usual one.
function showsWholeCover(mode, platformName, measuredRatio) {
    if (mode !== "platform" || measuredRatio <= 0 || keepsOwnShape(platformName))
        return false
    var expected = platformAspectRatio(platformName)
    return expected > 0 && Math.abs(measuredRatio - expected) / expected > platformRatioTolerance
}

// Largest frame of the given ratio that fits inside the available box.
function fitFrame(availableWidth, availableHeight, ratio) {
    var safeRatio = Math.max(0.01, ratio)
    return {
        width: Math.min(availableWidth, availableHeight * safeRatio),
        height: Math.min(availableHeight, availableWidth / safeRatio)
    }
}

