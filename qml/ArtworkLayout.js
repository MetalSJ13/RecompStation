.pragma library

// Pure cover-frame calculations shared by GameArtwork.qml and its tests.

// A measured image ratio more than this far (relative) from the platform's
// expected shape is treated as a different box format and keeps its own ratio.
// Within the tolerance the image is cropped to the platform frame, so this
// also caps how much of a cover can be trimmed (about 6% per edge).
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
// unless the measured ratio clearly differs. measuredRatio is 0 when no image
// is loaded. viewportRatio is the final fallback.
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
        if (expected > 0) {
            if (measuredRatio > 0
                    && Math.abs(measuredRatio - expected) / expected > platformRatioTolerance)
                return measuredRatio
            return expected
        }
    }
    return measuredRatio > 0 ? measuredRatio : viewportRatio
}

// Largest frame of the given ratio that fits inside the available box.
function fitFrame(availableWidth, availableHeight, ratio) {
    var safeRatio = Math.max(0.01, ratio)
    return {
        width: Math.min(availableWidth, availableHeight * safeRatio),
        height: Math.min(availableHeight, availableWidth / safeRatio)
    }
}

