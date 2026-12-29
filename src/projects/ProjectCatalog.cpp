#include "ProjectCatalog.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrl>
#include <QResource>
#include <QSet>
#include <QStringList>
#include <QSysInfo>

namespace {
QString normalizedArchitecture(const QString &architecture)
{
    const QString value = architecture.trimmed().toLower();
    if (value == QStringLiteral("x86_64")
        || value == QStringLiteral("amd64")
        || value == QStringLiteral("x64")) {
        return QStringLiteral("x86_64");
    }
    if (value == QStringLiteral("aarch64")
        || value == QStringLiteral("arm64")) {
        return QStringLiteral("aarch64");
    }
    return {};
}

bool validRepositoryPart(const QString &value)
{
    static const QRegularExpression pattern(QStringLiteral("^[A-Za-z0-9_.-]+$"));
    return pattern.match(value).hasMatch() && value != QStringLiteral(".")
        && value != QStringLiteral("..");
}

// A single file or folder name: no separators, no leading dot, no "..".
// Brackets are allowed: disc names keep them ("Valkyrie Profile (USA) (Disc 1)").
bool validFileName(const QString &value)
{
    static const QRegularExpression pattern(QStringLiteral("^[A-Za-z0-9_][A-Za-z0-9 _.'+()-]*$"));
    return value.size() <= 96 && pattern.match(value).hasMatch()
        && !value.contains(QStringLiteral(".."));
}

// A relative path of one or two names ("rom/game.z64"), each a valid name.
bool validRelativePath(const QString &value, int maximumParts = 2)
{
    const QStringList parts = value.split(QLatin1Char('/'));
    if (parts.isEmpty() || parts.size() > maximumParts)
        return false;
    for (const QString &part : parts) {
        if (!validFileName(part))
            return false;
    }
    return true;
}

// Launcher arguments: a flag ("--disc") or a placeholder RecompStation fills
// in with a path it chose ({romPath}, {gamePath}, {gameFolder}). Nothing else, so a catalog
// entry can't make a launcher run anything it wasn't built to.
bool parseArguments(const QJsonValue &value, const QStringList &placeholders, QStringList *arguments)
{
    static const QRegularExpression flag(QStringLiteral("^--?[a-z][a-z0-9-]{0,40}$"));
    // A plain value a launcher needs beside its flags: a number, or a file
    // in its own folder ("generated/main.dol"). No "..", no absolute paths.
    static const QRegularExpression number(QStringLiteral("^[0-9]{1,20}$"));
    if (!value.isUndefined() && !value.isArray())
        return false;
    for (const QJsonValue &entry : value.toArray()) {
        const QString argument = entry.toString();
        // A flag with the placeholder in it ("--game={gamePath}"), for
        // launchers that only take the game that way.
        const qsizetype equals = argument.indexOf(QLatin1Char('='));
        const bool flagWithPlaceholder = equals > 0 && flag.match(argument.left(equals)).hasMatch()
            && placeholders.contains(argument.mid(equals + 1));
        if (!placeholders.contains(argument) && !flagWithPlaceholder && !flag.match(argument).hasMatch()
            && !number.match(argument).hasMatch() && !validRelativePath(argument))
            return false;
        arguments->append(argument);
    }
    return arguments->size() <= 8;
}

// Environment for the launcher: only folder settings it reads, set to the
// folder RecompStation prepared. Variables that change how programs load or
// where the system looks for things are refused.
// A variable a launcher reads for a path. Variables that change how programs
// load or where the system looks for things are refused.
bool allowedVariableName(const QString &key)
{
    static const QRegularExpression name(QStringLiteral("^[A-Z][A-Z0-9_]{1,40}$"));
    return name.match(key).hasMatch() && !key.startsWith(QStringLiteral("LD_"))
        && !key.startsWith(QStringLiteral("XDG_")) && !key.startsWith(QStringLiteral("QT_"))
        && !key.startsWith(QStringLiteral("SDL_")) && !key.startsWith(QStringLiteral("WINE"))
        && !QStringList{QStringLiteral("PATH"), QStringLiteral("HOME"), QStringLiteral("SHELL"),
                        QStringLiteral("USER"), QStringLiteral("DISPLAY"),
                        QStringLiteral("WAYLAND_DISPLAY")}.contains(key);
}

bool parseEnvironment(const QJsonValue &value, QVariantMap *environment)
{
    if (!value.isUndefined() && !value.isObject())
        return false;
    const QJsonObject object = value.toObject();
    for (auto it = object.begin(); it != object.end(); ++it) {
        const QString key = it.key();
        if (!allowedVariableName(key) || it.value().toString() != QStringLiteral("{dataFolder}"))
            return false;
        environment->insert(key, it.value().toString());
    }
    return environment->size() <= 4;
}

// "fileExtensions": lower-case extensions the launcher reads.
bool parseExtensions(const QJsonObject &object, QStringList *extensions)
{
    static const QRegularExpression extension(QStringLiteral("^[a-z0-9]{1,5}$"));
    for (const QJsonValue &entry : object.value(QStringLiteral("fileExtensions")).toArray()) {
        const QString value = entry.toString().toLower();
        if (!extension.match(value).hasMatch())
            return false;
        extensions->append(value);
    }
    return true;
}

// Which folder a launcher keeps a file in. Only names are given: the folder
// is the launcher's own ("launcher"), or its user folder ("userdata"): the
// one SDL gives the app name (SDL_GetPrefPath), unless "linuxBase" (data,
// config) or "windowsBase" (roaming, local, launcher) say otherwise, or a
// portable copy's subfolder.
bool parseFolderEntry(const QJsonObject &entry, QVariantMap *parsed)
{
    static const QRegularExpression variable(QStringLiteral("^[A-Z][A-Z0-9_]{1,40}_DIR$"));
    const QString folder = entry.value(QStringLiteral("folder")).toString();
    const QString appName = entry.value(QStringLiteral("appName")).toString();
    const QString marker = entry.value(QStringLiteral("portableMarker")).toString();
    const QString subfolder = entry.value(QStringLiteral("portableSubfolder")).toString();
    const QString folderVariable = entry.value(QStringLiteral("folderVariable")).toString();
    const QString appOrg = entry.value(QStringLiteral("appOrg")).toString();
    const QString linuxBase = entry.value(QStringLiteral("linuxBase")).toString();
    const QString windowsBase = entry.value(QStringLiteral("windowsBase")).toString();
    const bool userdata = folder == QStringLiteral("userdata");
    if ((folder != QStringLiteral("launcher") && !userdata)
        || (userdata ? !validFileName(appName) : !appName.isEmpty())
        || (!marker.isEmpty() && (!validFileName(marker) || (!subfolder.isEmpty() && !validFileName(subfolder))))
        || (!appOrg.isEmpty() && (!userdata || !validFileName(appOrg)))
        || (marker.isEmpty() && !subfolder.isEmpty())
        || (!linuxBase.isEmpty() && (!userdata || !QStringList{QStringLiteral("data"), QStringLiteral("config")}.contains(linuxBase)))
        || (!windowsBase.isEmpty() && (!userdata || !QStringList{QStringLiteral("roaming"), QStringLiteral("local"),
                                                                 QStringLiteral("launcher")}.contains(windowsBase)))
        || (!folderVariable.isEmpty() && !variable.match(folderVariable).hasMatch()))
        return false;
    *parsed = QVariantMap{
        {QStringLiteral("folder"), folder}, {QStringLiteral("appName"), appName},
        {QStringLiteral("portableMarker"), marker}, {QStringLiteral("portableSubfolder"), subfolder},
        {QStringLiteral("folderVariable"), folderVariable}, {QStringLiteral("appOrg"), appOrg},
        {QStringLiteral("linuxBase"), linuxBase}, {QStringLiteral("windowsBase"), windowsBase},
        {QStringLiteral("markerBesideAppImage"), entry.value(QStringLiteral("markerBesideAppImage")).toBool()}};
    const QJsonValue linuxUsesOrg = entry.value(QStringLiteral("linuxUsesOrg"));
    if (!linuxUsesOrg.isUndefined() && (!linuxUsesOrg.isBool() || appOrg.isEmpty()))
        return false;
    parsed->insert(QStringLiteral("linuxUsesOrg"), linuxUsesOrg.toBool());
    return true;
}

// One file a launcher leaves once it has set the game up from the
// player's copy ("setUpFile": its folder, as parseFolderEntry, and the
// file). Once it is there, the game isn't handed over again.
bool parseSetUpFile(const QJsonValue &value, QVariantMap *parsed)
{
    const QJsonObject entry = value.toObject();
    const QString file = entry.value(QStringLiteral("file")).toString();
    QJsonObject folder = entry;
    folder.remove(QStringLiteral("file"));
    if (!value.isObject() || !validRelativePath(file, 3) || !parseFolderEntry(folder, parsed))
        return false;
    parsed->insert(QStringLiteral("file"), file);
    return true;
}

// One file a launcher remembers a path in ("selectFiles" entries, and a
// BIOS's): its folder, its name, and how the path is written in it.
bool parseSelectEntry(const QJsonObject &entry, QVariantMap *parsed)
{
    static const QRegularExpression key(QStringLiteral("^[A-Za-z][A-Za-z0-9_.]{0,40}$"));
    static const QRegularExpression section(QStringLiteral("^[A-Za-z][A-Za-z0-9_ .]{0,30}$"));
    static const QStringList keyed{QStringLiteral("quotedkey"), QStringLiteral("keyvalue"),
                                   QStringLiteral("inikey"), QStringLiteral("jsonkey"),
                                   QStringLiteral("jsonlist"), QStringLiteral("tomlkey")};
    if (!parseFolderEntry(entry, parsed))
        return false;
    const QString format = entry.value(QStringLiteral("format")).toString();
    const QString file = entry.value(QStringLiteral("file")).toString();
    const QString keyName = entry.value(QStringLiteral("key")).toString();
    const QString sectionName = entry.value(QStringLiteral("section")).toString();
    if (!(QStringList{QStringLiteral("whole"), QStringLiteral("firstline"), QStringLiteral("listline")}
              .contains(format) || keyed.contains(format))
        // in at most two subfolders ("session/launcher.json", or Simpsons
        // Wrestling's SimpsonsWrestling-data/game/launcher.txt beside its AppImage)
        || !validRelativePath(file, 3)
        || keyed.contains(format) == keyName.isEmpty()
        || (!keyName.isEmpty() && !key.match(keyName).hasMatch())
        // "section": an ini [section], or for jsonkey the object the key is in
        // (MediEvil's {"system": {"discPath": ...}}).
        || (!sectionName.isEmpty() && ((format != QStringLiteral("inikey") && format != QStringLiteral("jsonkey"))
                                       || !section.match(sectionName).hasMatch())))
        return false;
    // "existingOnly": the file is changed only once the launcher has
    // written it. Wheel Wizard treats a game path in a settings file it
    // didn't write as an earlier setup, and skips its first-start setup.
    const QJsonValue existingOnly = entry.value(QStringLiteral("existingOnly"));
    if (!existingOnly.isUndefined() && !existingOnly.isBool())
        return false;
    // "value": "folder" writes the game's folder instead of the game file,
    // for a launcher that lists the games in a folder.
    const QJsonValue value = entry.value(QStringLiteral("value"));
    const QString valueKind = value.toString();
    if (!value.isUndefined() && valueKind != QStringLiteral("folder"))
        return false;
    parsed->insert(QStringLiteral("value"), valueKind);
    parsed->insert(QStringLiteral("format"), format);
    parsed->insert(QStringLiteral("file"), file);
    parsed->insert(QStringLiteral("key"), keyName);
    parsed->insert(QStringLiteral("section"), sectionName);
    parsed->insert(QStringLiteral("existingOnly"), existingOnly.toBool());
    return true;
}

// "beforeUninstall": a program the launcher keeps (its folder, as
// parseFolderEntry, and the file) that removes what the launcher built
// outside its own folder, run when the player uninstalls the launcher.
// One per system ("linux", "windows"), with fixed arguments; on Windows
// {programFolder} is the folder the program is in. "extractAppImage": an
// AppImage run unpacked, as the launcher itself runs it (no FUSE needed).
bool parseBeforeUninstall(const QJsonValue &value, QVariantMap *parsed)
{
    static const QRegularExpression argument(QStringLiteral("^-{0,2}[A-Za-z0-9][A-Za-z0-9-]{0,40}$"));
    const QJsonObject object = value.toObject();
    if (!value.isObject() || object.isEmpty())
        return false;
    for (auto it = object.begin(); it != object.end(); ++it) {
        if (it.key() != QStringLiteral("linux") && it.key() != QStringLiteral("windows"))
            return false;
        QJsonObject entry = it.value().toObject();
        const QString file = entry.value(QStringLiteral("file")).toString();
        const QJsonArray arguments = entry.value(QStringLiteral("arguments")).toArray();
        const QJsonValue extract = entry.value(QStringLiteral("extractAppImage"));
        entry.remove(QStringLiteral("file"));
        entry.remove(QStringLiteral("arguments"));
        entry.remove(QStringLiteral("extractAppImage"));
        QVariantMap step;
        if (!it.value().isObject() || !validRelativePath(file, 3) || arguments.isEmpty() || arguments.size() > 8
            || (!extract.isUndefined() && (!extract.isBool() || it.key() != QStringLiteral("linux")))
            || !parseFolderEntry(entry, &step) || step.value(QStringLiteral("folder")) != QStringLiteral("userdata"))
            return false;
        QStringList list;
        for (const QJsonValue &item : arguments) {
            const QString text = item.toString();
            if (!argument.match(text).hasMatch()
                && !(text == QStringLiteral("{programFolder}") && it.key() == QStringLiteral("windows")))
                return false;
            list.append(text);
        }
        step.insert(QStringLiteral("file"), file);
        step.insert(QStringLiteral("arguments"), list);
        step.insert(QStringLiteral("extractAppImage"), extract.toBool());
        parsed->insert(it.key(), step);
    }
    return true;
}

// "bios": the launcher needs the player's own BIOS for a system as well
// ("system": "gba" or "ps1"), "required" or optional, and keeps where
// it is in one of its files ("selectFile", written like a game's) or finds
// it at a fixed place ("placeFile": folder and name, no placeholders).
bool parseBios(const QJsonValue &value, QVariantMap *bios)
{
    if (!value.isObject())
        return false;
    const QJsonObject object = value.toObject();
    for (const QString &name : object.keys()) {
        if (!QStringList{QStringLiteral("system"), QStringLiteral("required"),
                         QStringLiteral("selectFile"), QStringLiteral("placeFile")}.contains(name))
            return false;
    }
    const QJsonValue required = object.value(QStringLiteral("required"));
    const QString system = object.value(QStringLiteral("system")).toString();
    if ((system != QStringLiteral("gba") && system != QStringLiteral("ps1"))
        || !required.isBool()
        || object.contains(QStringLiteral("selectFile")) == object.contains(QStringLiteral("placeFile")))
        return false;
    *bios = QVariantMap{{QStringLiteral("system"), system},
                        {QStringLiteral("required"), required.toBool()}};
    QVariantMap parsed;
    if (object.contains(QStringLiteral("selectFile"))) {
        if (!parseSelectEntry(object.value(QStringLiteral("selectFile")).toObject(), &parsed))
            return false;
        bios->insert(QStringLiteral("selectFile"), parsed);
        return true;
    }
    const QJsonObject place = object.value(QStringLiteral("placeFile")).toObject();
    const QString file = place.value(QStringLiteral("file")).toString();
    if (!parseFolderEntry(place, &parsed) || file.contains(QLatin1Char('{')) || !validRelativePath(file))
        return false;
    parsed.insert(QStringLiteral("file"), file);
    bios->insert(QStringLiteral("placeFile"), parsed);
    return true;
}

// A Flatpak application ID: reverse-DNS, at least three parts
// ("org.snesrecomp.AckmanRecomp"), only letters, digits, "_" and "-".
bool validFlatpakAppId(const QString &appId)
{
    static const QRegularExpression pattern(
        QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*(\\.[A-Za-z_][A-Za-z0-9_-]*){2,}$"));
    return appId.size() <= 255 && pattern.match(appId).hasMatch();
}

// The optional "launch" recipe: how RecompStation hands the player's game
// file to this launcher. Returns false when the object is present but invalid.
bool parseLaunchRecipe(const QJsonObject &object, QVariantMap *recipe)
{
    const QString method = object.value(QStringLiteral("method")).toString();
    if (method == QStringLiteral("manual")) {
        *recipe = QVariantMap{{QStringLiteral("method"), method}};
        const QString note = object.value(QStringLiteral("firstStartNote")).toString().trimmed();
        if (note.size() > 300)
            return false;
        // "arguments": fixed options it always starts with (flags, numbers
        // and paths inside its own folder); the player still picks the game.
        QStringList arguments;
        if (!parseArguments(object.value(QStringLiteral("arguments")), {}, &arguments))
            return false;
        if (!arguments.isEmpty())
            recipe->insert(QStringLiteral("arguments"), arguments);
        // "installedStart": a program the launcher leaves in its own folder
        // once the game is set up, started instead from then on (per system:
        // "linux", "windows"); a path inside the launcher's folder.
        if (object.contains(QStringLiteral("installedStart"))) {
            const QJsonObject start = object.value(QStringLiteral("installedStart")).toObject();
            QVariantMap paths;
            for (const QString &key : start.keys()) {
                const QString path = start.value(key).toString();
                if ((key != QStringLiteral("linux") && key != QStringLiteral("windows"))
                    || !validRelativePath(path, 4))
                    return false;
                paths.insert(key, path);
            }
            if (paths.isEmpty())
                return false;
            recipe->insert(QStringLiteral("installedStart"), paths);
        }
        if (!note.isEmpty())
            recipe->insert(QStringLiteral("firstStartNote"), note);
        return true;
    }
    // recomplauncher: the project's own recomplauncher.json says how to set
    // the game up from the player's file and start it ("prepare", "start").
    // It's read from the project's repository at the installed release's tag
    // ("from": "repository", with its "path"), or from the release's files
    // ("from": "release"). Without it, the launcher is started on its own.
    if (method == QStringLiteral("recomplauncher")) {
        const QJsonObject manifest = object.value(QStringLiteral("manifest")).toObject();
        const QString from = manifest.value(QStringLiteral("from")).toString();
        const QString path = manifest.value(QStringLiteral("path")).toString();
        QStringList extensions;
        for (const QJsonValue &value : object.value(QStringLiteral("fileExtensions")).toArray())
            extensions.append(value.toString().toLower());
        static const QRegularExpression extension(QStringLiteral("^[a-z0-9]{1,8}$"));
        for (const QString &value : std::as_const(extensions)) {
            if (!extension.match(value).hasMatch())
                return false;
        }
        const QString note = object.value(QStringLiteral("firstStartNote")).toString().trimmed();
        if ((from != QStringLiteral("repository") && from != QStringLiteral("release"))
            || (from == QStringLiteral("repository") && !validRelativePath(path, 4))
            || (from == QStringLiteral("release") && !validFileName(path))
            || extensions.isEmpty() || note.size() > 300)
            return false;
        *recipe = QVariantMap{
            {QStringLiteral("method"), method},
            {QStringLiteral("manifest"), QVariantMap{{QStringLiteral("from"), from}, {QStringLiteral("path"), path}}},
            {QStringLiteral("fileExtensions"), extensions},
            {QStringLiteral("firstStartNote"), note}};
        // "leaveOutArguments": options of the project's start step that
        // RecompStation doesn't pass (one that skips the launcher's window).
        if (object.contains(QStringLiteral("leaveOutArguments"))) {
            static const QRegularExpression option(QStringLiteral("^--?[A-Za-z0-9][A-Za-z0-9-]{0,40}$"));
            const QJsonArray list = object.value(QStringLiteral("leaveOutArguments")).toArray();
            QStringList leaveOut;
            for (const QJsonValue &value : list) {
                if (!option.match(value.toString()).hasMatch())
                    return false;
                leaveOut.append(value.toString());
            }
            if (leaveOut.isEmpty() || leaveOut.size() > 5)
                return false;
            recipe->insert(QStringLiteral("leaveOutArguments"), leaveOut);
        }
        return true;
    }
    // discargument (disc images) and fileargument (cartridge ROMs) work the
    // same way: the game file itself is passed as an argument.
    if (method == QStringLiteral("discargument") || method == QStringLiteral("fileargument")) {
        // The game file goes in the arguments, or in a variable the launcher
        // reads ("gameVariable"), or both.
        QStringList arguments, windowsArguments;
        const QString gameVariable = object.value(QStringLiteral("gameVariable")).toString();
        // {gameFolder} is the folder that holds the game, for a launcher
        // that looks for its disc files in a folder.
        const QStringList placeholders{QStringLiteral("{gamePath}"), QStringLiteral("{gameFolder}")};
        // "windowsArguments": the Windows launcher's own, when they differ
        // (TMNT IV's Windows program takes only --rom <file>).
        if (!parseArguments(object.value(QStringLiteral("arguments")), placeholders, &arguments)
            || !parseArguments(object.value(QStringLiteral("windowsArguments")), placeholders, &windowsArguments)
            || (!gameVariable.isEmpty() && !allowedVariableName(gameVariable)))
            return false;
        // "prepare": the launcher is run with these arguments first, to set
        // the game up from the file, until it leaves the "done" file (a path
        // in its own folder); without one, every time before it starts.
        QVariantMap prepareStep;
        QStringList prepareArguments;
        if (object.contains(QStringLiteral("prepare"))) {
            const QJsonObject step = object.value(QStringLiteral("prepare")).toObject();
            const QString done = step.value(QStringLiteral("done")).toString();
            for (const QString &key : step.keys()) {
                if (key != QStringLiteral("arguments") && key != QStringLiteral("done"))
                    return false;
            }
            if (!parseArguments(step.value(QStringLiteral("arguments")), placeholders, &prepareArguments)
                || prepareArguments.isEmpty() || (!done.isEmpty() && !validRelativePath(done, 4)))
                return false;
            prepareStep = QVariantMap{{QStringLiteral("arguments"), prepareArguments},
                                      {QStringLiteral("done"), done}};
        }
        const auto handsOver = [&placeholders](const QStringList &list) {
            for (const QString &argument : list) {
                for (const QString &placeholder : {placeholders.at(0), placeholders.at(1)}) {
                    if (argument == placeholder || argument.endsWith(QLatin1Char('=') + placeholder))
                        return true;
                }
            }
            return false;
        };
        if (gameVariable.isEmpty() && !handsOver(arguments) && !handsOver(prepareArguments))
            return false;
        // "dataFolder": a launcher that keeps its game and data where a
        // variable points (Layton's RECOMPLAUNCHER_DATA, else in
        // ~/.local/share) gets a folder in its own install folder instead,
        // so a "done" file it leaves there can be checked and is kept with it.
        QVariantMap dataFolderEntry;
        if (object.contains(QStringLiteral("dataFolder"))) {
            const QJsonObject entry = object.value(QStringLiteral("dataFolder")).toObject();
            const QString variable = entry.value(QStringLiteral("variable")).toString();
            const QString folder = entry.value(QStringLiteral("folder")).toString();
            if (entry.size() != 2 || !allowedVariableName(variable) || !validRelativePath(folder, 2))
                return false;
            dataFolderEntry = QVariantMap{{QStringLiteral("variable"), variable},
                                          {QStringLiteral("folder"), folder}};
        }
        if (object.contains(QStringLiteral("windowsArguments")) && gameVariable.isEmpty()
            && !handsOver(windowsArguments) && !handsOver(prepareArguments))
            return false;
        static const QRegularExpression extension(QStringLiteral("^[a-z0-9]{1,5}$"));
        QStringList extensions;
        for (const QJsonValue &entry : object.value(QStringLiteral("fileExtensions")).toArray()) {
            const QString value = entry.toString().toLower();
            if (!extension.match(value).hasMatch())
                return false;
            extensions.append(value);
        }
        const QString note = object.value(QStringLiteral("firstStartNote")).toString().trimmed();
        if (note.size() > 200)
            return false;
        *recipe = QVariantMap{
            {QStringLiteral("method"), method},
            {QStringLiteral("arguments"), arguments},
            {QStringLiteral("fileExtensions"), extensions},
            {QStringLiteral("firstStartNote"), note}
        };
        if (!gameVariable.isEmpty())
            recipe->insert(QStringLiteral("gameVariable"), gameVariable);
        if (object.contains(QStringLiteral("windowsArguments")))
            recipe->insert(QStringLiteral("windowsArguments"), windowsArguments);
        if (!prepareStep.isEmpty())
            recipe->insert(QStringLiteral("prepare"), prepareStep);
        if (!dataFolderEntry.isEmpty())
            recipe->insert(QStringLiteral("dataFolder"), dataFolderEntry);
        // "otherFileNote": what to do with a copy in a file type it can't
        // read (Hot Wheels: convert an .rvz to .iso with Dolphin).
        const QString otherFileNote = object.value(QStringLiteral("otherFileNote")).toString().trimmed();
        if (otherFileNote.size() > 200)
            return false;
        if (!otherFileNote.isEmpty())
            recipe->insert(QStringLiteral("otherFileNote"), otherFileNote);
        // "setUpFile": a launcher that installs the game from the file it's
        // given (Ninja Gaiden Black) gets it only until it has done so;
        // after that it starts on its own, with no arguments.
        if (object.contains(QStringLiteral("setUpFile"))) {
            QVariantMap setUp;
            if (!prepareStep.isEmpty() || !parseSetUpFile(object.value(QStringLiteral("setUpFile")), &setUp))
                return false;
            recipe->insert(QStringLiteral("setUpFile"), setUp);
        }
        return true;
    }
    // selectfile: the game file is written into the launcher's own settings
    // file(s), so its launcher opens with the game chosen but not started.
    // Only names are given: the folder is the launcher's own, or the one SDL
    // gives the app name (SDL_GetPrefPath), or a portable copy's subfolder.
    if (method == QStringLiteral("selectfile")) {
        QStringList arguments;
        if (!parseArguments(object.value(QStringLiteral("arguments")), {}, &arguments))
            return false;
        QStringList extensions;
        if (!parseExtensions(object, &extensions))
            return false;
        const QJsonArray files = object.value(QStringLiteral("selectFiles")).toArray();
        // "windowsRegistry": a Windows launcher that remembers its game in the
        // registry (HKEY_CURRENT_USER), not in a file: {key, value}.
        QVariantMap registry;
        if (object.contains(QStringLiteral("windowsRegistry"))) {
            static const QRegularExpression registryKey(
                QStringLiteral(R"(^Software(\\[A-Za-z0-9][A-Za-z0-9 _.-]{0,40}){1,4}$)"));
            static const QRegularExpression registryValue(QStringLiteral("^[A-Za-z][A-Za-z0-9_ ]{0,40}$"));
            const QJsonObject entry = object.value(QStringLiteral("windowsRegistry")).toObject();
            const QString keyPath = entry.value(QStringLiteral("key")).toString();
            const QString valueName = entry.value(QStringLiteral("value")).toString();
            if (entry.size() != 2 || !registryKey.match(keyPath).hasMatch()
                || !registryValue.match(valueName).hasMatch())
                return false;
            registry = QVariantMap{{QStringLiteral("key"), keyPath}, {QStringLiteral("value"), valueName}};
        }
        if ((files.isEmpty() && registry.isEmpty()) || files.size() > 3)
            return false;
        QVariantList selectFiles;
        for (const QJsonValue &value : files) {
            QVariantMap parsed;
            if (!parseSelectEntry(value.toObject(), &parsed))
                return false;
            selectFiles.append(parsed);
        }
        const QString note = object.value(QStringLiteral("firstStartNote")).toString().trimmed();
        if (note.size() > 200)
            return false;
        // "handOverOnly": the versions of the game (SHA-1) the launcher
        // takes as they are; another version is left for the launcher's
        // own picker, which turns it into one (MOTHER 3: the Japanese ROM
        // and a translation patch), with "otherwise" said in Game Details.
        QStringList handOverSha1;
        QString otherVersionNote;
        if (object.contains(QStringLiteral("handOverOnly"))) {
            const QJsonObject only = object.value(QStringLiteral("handOverOnly")).toObject();
            static const QRegularExpression sha1Pattern(QStringLiteral("^[0-9a-f]{40}$"));
            const QJsonArray hashes = only.value(QStringLiteral("sha1")).toArray();
            otherVersionNote = only.value(QStringLiteral("otherwise")).toString().trimmed();
            if (only.size() != 2 || hashes.isEmpty() || hashes.size() > 8
                || otherVersionNote.isEmpty() || otherVersionNote.size() > 200)
                return false;
            for (const QJsonValue &hash : hashes) {
                if (!sha1Pattern.match(hash.toString()).hasMatch())
                    return false;
                handOverSha1.append(hash.toString());
            }
        }
        *recipe = QVariantMap{
            {QStringLiteral("method"), method},
            {QStringLiteral("arguments"), arguments},
            {QStringLiteral("fileExtensions"), extensions},
            {QStringLiteral("selectFiles"), selectFiles},
            {QStringLiteral("firstStartNote"), note}
        };
        if (!handOverSha1.isEmpty()) {
            recipe->insert(QStringLiteral("handOverSha1"), handOverSha1);
            recipe->insert(QStringLiteral("otherVersionNote"), otherVersionNote);
        }
        if (!registry.isEmpty())
            recipe->insert(QStringLiteral("windowsRegistry"), registry);
        // "setOnce": a setting of the launcher's own JSON file changed once,
        // on the first Play, when the launcher's copy already has the key
        // (Digimon Rumble Arena 2's launcher comes set to Portuguese). The
        // player's own choice in the launcher is kept from then on.
        if (object.contains(QStringLiteral("setOnce"))) {
            static const QRegularExpression setting(QStringLiteral("^[A-Za-z0-9_.\\- ]{1,40}$"));
            const QJsonArray settings = object.value(QStringLiteral("setOnce")).toArray();
            if (settings.isEmpty() || settings.size() > 3)
                return false;
            QVariantList setOnce;
            for (const QJsonValue &value : settings) {
                QJsonObject entry = value.toObject();
                const QString text = entry.take(QStringLiteral("set")).toString();
                QVariantMap parsed;
                if (!setting.match(text).hasMatch() || !parseSelectEntry(entry, &parsed)
                    || parsed.value(QStringLiteral("format")).toString() != QStringLiteral("jsonkey")
                    || !parsed.value(QStringLiteral("value")).toString().isEmpty())
                    return false;
                parsed.insert(QStringLiteral("set"), text);
                setOnce.append(parsed);
            }
            recipe->insert(QStringLiteral("setOnce"), setOnce);
        }
        return true;
    }
    // placefile: the game file itself is put where the launcher looks for it
    // (beside its program, or in its own folder), under a name it looks for.
    // A launcher that finds the game there and builds or starts from it.
    if (method == QStringLiteral("placefile")) {
        QStringList arguments, windowsArguments;
        const QStringList placeholders{QStringLiteral("{placedPath}")};
        QStringList extensions;
        const QJsonObject entry = object.value(QStringLiteral("placeFile")).toObject();
        QVariantMap parsed;
        // The name it gets: fixed, or the file's own ({name}), or a fixed
        // name with the file's extension ("GMPE01_00.{ext}"); in up to one
        // subfolder ("roms/{name}").
        const QString file = entry.value(QStringLiteral("file")).toString();
        QString checked = file;
        // {n}: a game on several discs places each disc, numbered ("discs/
        // Disc {n}.{ext}"); a .cue's tracks go beside it under their names.
        checked.replace(QStringLiteral("{name}"), QStringLiteral("game.iso"))
            .replace(QStringLiteral("{ext}"), QStringLiteral("iso"))
            .replace(QStringLiteral("{n}"), QStringLiteral("1")); // (as often as the path needs it)
        if (!parseArguments(object.value(QStringLiteral("arguments")), placeholders, &arguments)
            || !parseArguments(object.value(QStringLiteral("windowsArguments")), placeholders, &windowsArguments)
            || !parseExtensions(object, &extensions) || extensions.isEmpty()
            || !parseFolderEntry(entry, &parsed)
            || file.count(QStringLiteral("{name}")) > 1 || file.count(QStringLiteral("{ext}")) > 1
            || (file.contains(QStringLiteral("{n}")) && file.contains(QStringLiteral("{name}")))
            || (file.contains(QStringLiteral("{name}")) && !file.endsWith(QStringLiteral("{name}")))
            || !validRelativePath(checked, file.contains(QStringLiteral("{n}")) ? 3 : 2))
            return false;
        parsed.insert(QStringLiteral("file"), file);
        // "copy": the launcher rewrites the file it is given (Chrono Trigger's
        // Belthasar re-saves the ROM it takes), so it gets a copy, never a
        // link to the library's file.
        const QJsonValue copy = entry.value(QStringLiteral("copy"));
        if (!copy.isUndefined() && !copy.isBool())
            return false;
        parsed.insert(QStringLiteral("copy"), copy.toBool());
        const QString note = object.value(QStringLiteral("firstStartNote")).toString().trimmed();
        if (note.size() > 200)
            return false;
        *recipe = QVariantMap{
            {QStringLiteral("method"), method},
            {QStringLiteral("arguments"), arguments},
            {QStringLiteral("fileExtensions"), extensions},
            {QStringLiteral("placeFile"), parsed},
            {QStringLiteral("firstStartNote"), note}
        };
        if (object.contains(QStringLiteral("windowsArguments")))
            recipe->insert(QStringLiteral("windowsArguments"), windowsArguments);
        // "setUpFile": a launcher that copies what it needs out of the placed
        // file (Halo's maps folder) gets it only until it has; then the
        // placed file is taken away again. Not with numbered discs, and not
        // with arguments that name the placed file.
        if (object.contains(QStringLiteral("setUpFile"))) {
            QVariantMap setUp;
            const auto namesPlaced = [](const QStringList &list) {
                for (const QString &argument : list) {
                    if (argument.contains(QStringLiteral("{placedPath}")))
                        return true;
                }
                return false;
            };
            if (file.contains(QStringLiteral("{n}")) || namesPlaced(arguments) || namesPlaced(windowsArguments)
                || !parseSetUpFile(object.value(QStringLiteral("setUpFile")), &setUp))
                return false;
            recipe->insert(QStringLiteral("setUpFile"), setUp);
        }
        return true;
    }
    if (method != QStringLiteral("n64recomp") && method != QStringLiteral("harbourmasters")
        && method != QStringLiteral("romfolder"))
        return false;
    const bool romFolder = method == QStringLiteral("romfolder");
    // HarbourMasters launchers that only take the game file from their own
    // file picker: nothing is placed for them, so no ROM file name.
    const bool picksGameFile = method == QStringLiteral("harbourmasters")
        && object.value(QStringLiteral("picksGameFile")).toBool();
    if (object.contains(QStringLiteral("picksGameFile")) && method != QStringLiteral("harbourmasters"))
        return false;

    const QString dataFolder = object.value(QStringLiteral("dataFolder")).toString();
    const QString romFileName = object.value(QStringLiteral("romFileName")).toString();
    const QString romName = object.value(QStringLiteral("romName")).toString().trimmed();
    const QString romXxh3 = object.value(QStringLiteral("romXxh3")).toString().toUpper();
    const QString romSha1 = object.value(QStringLiteral("romSha1")).toString().toLower();
    // romfolder launchers that read the ROM from their own folder (no setting
    // or argument points them elsewhere): the ROM is placed in the install folder.
    const bool installFolder = romFolder && object.value(QStringLiteral("installFolder")).toBool();
    if (object.contains(QStringLiteral("installFolder")) && !romFolder)
        return false;
    const QString romVersion = object.value(QStringLiteral("romVersion")).toString().trimmed();
    const QString graphicsFile = object.value(QStringLiteral("graphicsFile")).toString();
    static const QRegularExpression hashPattern(QStringLiteral("^[0-9A-F]{16}$"));
    static const QRegularExpression sha1Pattern(QStringLiteral("^[0-9a-f]{40}$"));
    // romfolder launchers may keep the ROM one folder down ("rom/game.z64"),
    // and may read the name from the ROM themselves (no romName).
    if ((installFolder ? !dataFolder.isEmpty() : !validFileName(dataFolder))
        || (!(picksGameFile && romFileName.isEmpty())
            && (!(romFolder ? validRelativePath(romFileName) : validFileName(romFileName))
                || !romFileName.endsWith(QStringLiteral(".z64"))))
        || (romName.isEmpty() && !romFolder) || romName.size() > 20
        || (!romXxh3.isEmpty() && !hashPattern.match(romXxh3).hasMatch())
        || (!romSha1.isEmpty() && (!sha1Pattern.match(romSha1).hasMatch() || !romXxh3.isEmpty()))
        || (installFolder && !object.value(QStringLiteral("environment")).toObject().isEmpty())
        || (!graphicsFile.isEmpty()
            && (!validFileName(graphicsFile) || !graphicsFile.endsWith(QStringLiteral(".json"))))) {
        return false;
    }
    if ((method == QStringLiteral("n64recomp") || romFolder) && romXxh3.isEmpty() && romSha1.isEmpty())
        return false;

    QStringList arguments;
    QVariantMap environment;
    const QString savesSubfolder = object.value(QStringLiteral("savesSubfolder")).toString();
    if (romFolder) {
        if (!parseArguments(object.value(QStringLiteral("arguments")), {QStringLiteral("{romPath}")}, &arguments)
            || !parseEnvironment(object.value(QStringLiteral("environment")), &environment)
            || (!savesSubfolder.isEmpty() && !validRelativePath(savesSubfolder)))
            return false;
    } else if (object.contains(QStringLiteral("arguments")) || object.contains(QStringLiteral("environment"))) {
        return false;
    }

    QStringList dataFiles;
    for (const QJsonValue &value : object.value(QStringLiteral("dataFiles")).toArray()) {
        QString name = value.toString();
        // "*" is allowed as a simple wildcard, nothing else.
        if (!validFileName(QString(name).replace(QLatin1Char('*'), QLatin1Char('x'))))
            return false;
        dataFiles.append(name);
    }

    *recipe = QVariantMap{
        {QStringLiteral("method"), method},
        {QStringLiteral("dataFolder"), dataFolder},
        {QStringLiteral("romFileName"), romFileName},
        {QStringLiteral("romName"), romName},
        {QStringLiteral("romXxh3"), romXxh3},
        {QStringLiteral("romSha1"), romSha1},
        {QStringLiteral("romVersion"), romVersion},
        {QStringLiteral("graphicsFile"), graphicsFile},
        {QStringLiteral("dataFiles"), dataFiles}
    };
    if (picksGameFile)
        recipe->insert(QStringLiteral("picksGameFile"), true);
    if (installFolder)
        recipe->insert(QStringLiteral("installFolder"), true);
    if (romFolder) {
        recipe->insert(QStringLiteral("arguments"), arguments);
        recipe->insert(QStringLiteral("environment"), environment);
        if (!savesSubfolder.isEmpty())
            recipe->insert(QStringLiteral("savesSubfolder"), savesSubfolder);
    }
    return true;
}
}

ProjectCatalog::ProjectCatalog(QObject *parent)
    : QObject(parent)
{
    // Explicit registration also ensures the resource object is retained by
    // linkers when this class is used from a separate test executable.
    Q_INIT_RESOURCE(projects);

    QFile file(QStringLiteral(":/data/projects.json"));
    if (!file.open(QIODevice::ReadOnly)) {
        m_errorString = QStringLiteral("The bundled project catalog could not be opened.");
        return;
    }

    QString error;
    if (!parseCatalog(file.readAll(), &m_projects, &error)) {
        m_errorString = error;
        return;
    }
    m_loaded = true;
}

bool ProjectCatalog::isLoaded() const
{
    return m_loaded;
}

QString ProjectCatalog::launchManifestUrl(const QString &projectId, const QString &releaseTag) const
{
    const QVariantMap entry = project(projectId);
    const QVariantMap manifest = entry.value(QStringLiteral("launch")).toMap()
                                     .value(QStringLiteral("manifest")).toMap();
    const QString owner = entry.value(QStringLiteral("repositoryOwner")).toString();
    const QString repository = entry.value(QStringLiteral("repositoryName")).toString();
    if (manifest.isEmpty() || owner.isEmpty() || repository.isEmpty() || releaseTag.isEmpty())
        return {};
    const QString tag = QString::fromUtf8(QUrl::toPercentEncoding(releaseTag));
    const QString path = manifest.value(QStringLiteral("path")).toString();
    if (manifest.value(QStringLiteral("from")).toString() == QStringLiteral("release"))
        return QStringLiteral("https://github.com/%1/%2/releases/download/%3/%4")
            .arg(owner, repository, tag, path);
    return QStringLiteral("https://raw.githubusercontent.com/%1/%2/%3/%4").arg(owner, repository, tag, path);
}

QString ProjectCatalog::errorString() const
{
    return m_errorString;
}

QString ProjectCatalog::currentArchitecture() const
{
    return normalizeArchitecture(QSysInfo::currentCpuArchitecture());
}

bool ProjectCatalog::loadFromJson(const QByteArray &json)
{
    QVariantList parsed;
    QString error;
    if (!parseCatalog(json, &parsed, &error)) {
        m_errorString = error;
        return false;
    }
    m_projects = parsed;
    m_errorString.clear();
    m_loaded = true;
    return true;
}

QString ProjectCatalog::systemForKernelType(const QString &kernelType)
{
    const QString value = kernelType.trimmed().toLower();
    if (value == QStringLiteral("linux"))
        return QStringLiteral("linux");
    if (value == QStringLiteral("winnt"))
        return QStringLiteral("windows");
    return {};
}

QString ProjectCatalog::currentSystem() const
{
    // Asked of the running kernel, not decided when compiling.
    return systemForKernelType(QSysInfo::kernelType());
}

QString ProjectCatalog::currentBuild() const
{
    const QString system = currentSystem();
    const QString architecture = currentArchitecture();
    if (system.isEmpty() || architecture.isEmpty())
        return {};
    return system + QLatin1Char('-') + architecture;
}

QString ProjectCatalog::resolveBuild(const QString &build) const
{
    if (build.trimmed().isEmpty())
        return currentBuild();
    const QString value = build.trimmed().toLower();
    const int dash = value.indexOf(QLatin1Char('-'));
    if (dash < 0) {
        const QString architecture = normalizeArchitecture(value);
        const QString system = currentSystem();
        return architecture.isEmpty() || system.isEmpty()
            ? QString() : system + QLatin1Char('-') + architecture;
    }
    const QString system = value.left(dash);
    const QString architecture = normalizeArchitecture(value.mid(dash + 1));
    if ((system != QStringLiteral("linux") && system != QStringLiteral("windows"))
        || architecture.isEmpty())
        return {};
    return system + QLatin1Char('-') + architecture;
}

QStringList ProjectCatalog::availableBuilds(const QString &projectId) const
{
    QStringList keys = project(projectId).value(QStringLiteral("builds")).toMap().keys();
    keys.sort();
    return keys;
}

QVariantMap ProjectCatalog::buildRules(const QString &projectId, const QString &build) const
{
    const QString key = resolveBuild(build);
    if (key.isEmpty())
        return {};
    return project(projectId).value(QStringLiteral("builds")).toMap().value(key).toMap();
}

QString ProjectCatalog::buildLabel(const QString &build) const
{
    const QString key = resolveBuild(build);
    const int dash = key.indexOf(QLatin1Char('-'));
    if (dash < 0)
        return QStringLiteral("this system");
    const QString system = key.left(dash) == QStringLiteral("windows")
        ? QStringLiteral("Windows") : QStringLiteral("Linux");
    const QString architecture = key.mid(dash + 1);
    return architecture == QStringLiteral("x86_64")
        ? QStringLiteral("64-bit %1 (x86_64)").arg(system)
        : QStringLiteral("%1 on %2").arg(system, architecture);
}

QVariantList ProjectCatalog::projects() const
{
    return m_projects;
}

QStringList ProjectCatalog::supportedPlatforms() const
{
    QStringList platforms;
    for (const QVariant &entry : m_projects) {
        const QString platform = entry.toMap().value(QStringLiteral("platform")).toString();
        if (entry.toMap().value(QStringLiteral("tool")).toBool())
            continue;
        if (!platform.isEmpty() && !platforms.contains(platform))
            platforms.append(platform);
        for (const QString &other : entry.toMap().value(QStringLiteral("alsoPlatforms")).toStringList()) {
            if (!platforms.contains(other))
                platforms.append(other);
        }
    }
    return platforms;
}

QVariantMap ProjectCatalog::project(const QString &projectId) const
{
    for (const QVariant &entry : m_projects) {
        const QVariantMap item = entry.toMap();
        if (item.value(QStringLiteral("id")).toString() == projectId)
            return item;
    }
    return {};
}

QString ProjectCatalog::normalizeGameTitle(const QString &title)
{
    // A file name's tags ("(Japan)", "[!]", "(Rev 1)") aren't part of the
    // game's name: a game the library couldn't name from its metadata keeps
    // them, and still matches its launchers (Super Bomber Man 5 (Japan)).
    static const QRegularExpression tags(QStringLiteral(R"(\s*[\(\[][^\)\]]*[\)\]])"));
    QString withoutTags = title;
    withoutTags.remove(tags);
    QString normalized;
    normalized.reserve(withoutTags.size());
    for (const QChar character : std::as_const(withoutTags)) {
        if (character.isLetterOrNumber())
            normalized.append(character.toCaseFolded());
    }
    return normalized;
}

QString ProjectCatalog::normalizeArchitecture(const QString &architecture)
{
    return normalizedArchitecture(architecture);
}

QVariantList ProjectCatalog::projectsForGame(const QString &metadataTitle,
                                             const QString &platform) const
{
    QVariantList matches;
    if (!m_loaded || metadataTitle.trimmed().isEmpty() || platform.trimmed().isEmpty())
        return matches;

    const QString normalizedTitle = normalizeGameTitle(metadataTitle);
    for (const QVariant &entry : m_projects) {
        const QVariantMap item = entry.toMap();
        if (item.value(QStringLiteral("platform")).toString() != platform
            && !item.value(QStringLiteral("alsoPlatforms")).toStringList().contains(platform))
            continue;

        const QVariantList aliases = item.value(QStringLiteral("gameTitles")).toList();
        for (const QVariant &alias : aliases) {
            if (normalizeGameTitle(alias.toString()) == normalizedTitle) {
                matches.append(item);
                break;
            }
        }
    }
    return matches;
}

QString ProjectCatalog::explainNoCompatibleAsset(const QString &projectId,
                                                const QVariantList &assets,
                                                const QString &build) const
{
    const QString key = resolveBuild(build);
    const bool forWindows = key.startsWith(QStringLiteral("windows-"));
    const QString system = buildLabel(key);
    const QVariantMap rules = buildRules(projectId, key);
    if (rules.isEmpty())
        return QStringLiteral("This project has no package for %1 in RecompStation's catalog.").arg(system);
    if (assets.isEmpty())
        return QStringLiteral("The latest release has no downloads attached; the project may only publish its source code.");

    // What the release offers instead, from the file names.
    bool windows = false, mac = false, linuxArm = false, linuxOther = false, flatpak = false, android = false;
    static const QRegularExpression windowsName(QStringLiteral("(win(dows)?(32|64)?[^a-z]|\\.exe$|\\.msi$|msvc)"),
                                                QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression macName(QStringLiteral("(mac|darwin|osx|\\.dmg$|apple)"),
                                            QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression armName(QStringLiteral("(arm64|aarch64|armhf)"),
                                            QRegularExpression::CaseInsensitiveOption);
    for (const QVariant &entry : assets) {
        const QString name = entry.toMap().value(QStringLiteral("name")).toString();
        const QString lower = name.toLower();
        if (lower.endsWith(QStringLiteral(".flatpak")) || lower.contains(QStringLiteral("flatpak")))
            flatpak = true;
        else if (lower.endsWith(QStringLiteral(".apk")) || lower.contains(QStringLiteral("android")))
            android = true;
        // macOS first: "darwin" contains "win".
        else if (macName.match(name).hasMatch())
            mac = true;
        // The trailing space lets "win64" end a name; ".exe" must end it.
        else if (windowsName.match(name + QLatin1Char(' ')).hasMatch() || windowsName.match(name).hasMatch())
            windows = true;
        else if (lower.contains(QStringLiteral("linux")) || lower.endsWith(QStringLiteral(".appimage")))
            (armName.match(name).hasMatch() ? linuxArm : linuxOther) = true;
    }
    if (forWindows) {
        if (windows)
            return QStringLiteral("The latest release's Windows package isn't in a form RecompStation recognises; "
                                  "the project may have renamed its files, or only offer an installer.");
        if (linuxOther || linuxArm || flatpak)
            return QStringLiteral("The latest release has no Windows package; it offers Linux only.");
        return QStringLiteral("The latest release has no package for %1.").arg(system);
    }
    if (flatpak)
        return QStringLiteral("The latest release offers Linux only as a Flatpak, and RecompStation's catalog "
                              "doesn't install this project as one yet.");
    if (linuxArm && !linuxOther)
        return QStringLiteral("The latest release has a Linux package only for ARM computers, not for %1.").arg(system);
    if (linuxOther)
        return QStringLiteral("The latest release's Linux package isn't in a form RecompStation recognises; "
                              "the project may have renamed its files.");
    QStringList offered;
    if (windows) offered << QStringLiteral("Windows");
    if (mac) offered << QStringLiteral("macOS");
    if (android) offered << QStringLiteral("Android");
    if (!offered.isEmpty())
        return QStringLiteral("The latest release has no Linux package; it offers %1 only.")
            .arg(offered.join(QStringLiteral(" and ")));
    return QStringLiteral("The latest release has no package for %1.").arg(system);
}

QVariantList ProjectCatalog::compatibleAssets(const QString &projectId,
                                               const QVariantList &assets,
                                               const QString &build) const
{
    const QString key = resolveBuild(build);
    QVariantList compatible;
    if (key.isEmpty())
        return compatible;
    for (const QVariant &entry : assets) {
        const QVariantMap asset = entry.toMap();
        const QString name = asset.value(QStringLiteral("name")).toString();
        if (isAssetCompatible(projectId, key, name))
            compatible.append(asset);
    }
    return compatible;
}

bool ProjectCatalog::isAssetCompatible(const QString &projectId,
                                       const QString &build,
                                       const QString &assetName) const
{
    if (assetName.trimmed().isEmpty())
        return false;
    const QVariantMap rules = buildRules(projectId, build);
    if (rules.isEmpty())
        return false;

    const QRegularExpression pattern(
        rules.value(QStringLiteral("assetNameRegex")).toString(),
        QRegularExpression::CaseInsensitiveOption);
    return pattern.isValid() && pattern.match(assetName).hasMatch();
}

bool ProjectCatalog::parseCatalog(const QByteArray &json,
                                  QVariantList *projects,
                                  QString *errorMessage)
{
    auto fail = [errorMessage](const QString &message) {
        if (errorMessage)
            *errorMessage = message;
        return false;
    };

    if (!projects)
        return fail(QStringLiteral("A project catalog output destination is required."));

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject())
        return fail(QStringLiteral("The project catalog contains invalid JSON."));

    const QJsonObject root = document.object();
    if (root.value(QStringLiteral("schemaVersion")).toInt() != 1
        || !root.value(QStringLiteral("projects")).isArray()) {
        return fail(QStringLiteral("The project catalog has an unsupported schema."));
    }

    QVariantList parsedProjects;
    QSet<QString> projectIds;
    const QJsonArray entries = root.value(QStringLiteral("projects")).toArray();
    for (const QJsonValue &value : entries) {
        if (!value.isObject())
            return fail(QStringLiteral("Every project catalog entry must be an object."));

        const QJsonObject object = value.toObject();
        const QString id = object.value(QStringLiteral("id")).toString().trimmed();
        const QString name = object.value(QStringLiteral("name")).toString().trimmed();
        const QString platform = object.value(QStringLiteral("platform")).toString().trimmed();
        const QString developmentStatus =
            object.value(QStringLiteral("developmentStatus")).toString().trimmed();
        const QString owner = object.value(QStringLiteral("repositoryOwner")).toString().trimmed();
        const QString repository = object.value(QStringLiteral("repositoryName")).toString().trimmed();
        const QJsonArray titles = object.value(QStringLiteral("gameTitles")).toArray();
        // A tool other launchers use (build tools), not a launcher for a
        // game: it has no game titles and never shows in the library.
        const QJsonValue toolValue = object.value(QStringLiteral("tool"));
        const bool tool = toolValue.toBool(false);
        const QJsonValue toolchainValue = object.value(QStringLiteral("toolchain"));
        const QString toolchain = toolchainValue.toString().trimmed();
        // "builds" keyed "<system>-<architecture>".
        const QJsonObject buildObjects = object.value(QStringLiteral("builds")).toObject();
        static const QRegularExpression idPattern(QStringLiteral("^[a-z0-9][a-z0-9-]*$"));
        static const QRegularExpression platformPattern(
            QStringLiteral("^[A-Za-z0-9][A-Za-z0-9 _-]*$"));
        if (!idPattern.match(id).hasMatch() || projectIds.contains(id)
            || name.isEmpty() || !platformPattern.match(platform).hasMatch()
            || !validRepositoryPart(owner) || !validRepositoryPart(repository)
            || (titles.isEmpty() != tool) || buildObjects.isEmpty()
            || (object.contains(QStringLiteral("tool")) && !toolValue.isBool())
            || (object.contains(QStringLiteral("toolchain"))
                && (!toolchainValue.isString() || !idPattern.match(toolchain).hasMatch() || tool))
            || !QStringList{QStringLiteral("playable"), QStringLiteral("beta"),
                            QStringLiteral("alpha"), QStringLiteral("in_progress"),
                            QStringLiteral("abandoned")}.contains(developmentStatus)) {
            return fail(QStringLiteral("A project catalog entry is missing valid required fields."));
        }

        QVariantList gameTitles;
        for (const QJsonValue &titleValue : titles) {
            const QString title = titleValue.toString().trimmed();
            if (title.isEmpty())
                return fail(QStringLiteral("Project game-title aliases cannot be empty."));
            gameTitles.append(title);
        }

        QVariantMap buildRulesByKey;
        for (auto it = buildObjects.begin(); it != buildObjects.end(); ++it) {
            const QString key = it.key().trimmed().toLower();
            const int dash = key.indexOf(QLatin1Char('-'));
            const QString system = dash > 0 ? key.left(dash) : QString();
            QString architecture = dash > 0 ? normalizedArchitecture(key.mid(dash + 1)) : QString();
            if (system != QStringLiteral("linux") && system != QStringLiteral("windows"))
                architecture.clear();
            const QJsonObject rule = it.value().toObject();
            const QString regexText = rule.value(QStringLiteral("assetNameRegex")).toString();
            const QString packageFormat = rule.value(QStringLiteral("packageFormat")).toString();
            const QString executablePath = rule.value(QStringLiteral("executablePath")).toString();
            const QStringList executablePathParts = executablePath.split(QStringLiteral("/"), Qt::SkipEmptyParts);
            const bool unsafeExecutablePath = executablePath.startsWith(QStringLiteral("/"))
                || executablePath.contains(QLatin1Char('\\'))
                || executablePathParts.contains(QStringLiteral(".."));
            const QRegularExpression regex(regexText, QRegularExpression::CaseInsensitiveOption);
            // Windows builds: portable downloads only (a .zip, .tar.gz or
            // .tar.xz, or a single .exe that runs from its folder);
            // installers are never run.
            const bool windowsBuild = system == QStringLiteral("windows");
            // A Windows build may leave executablePath out: the installer then
            // picks the download's one main .exe.
            // A .tar.gz or .tar.xz is as portable as a zip, but the program
            // in it must be named.
            const bool windowsArchive = packageFormat == QStringLiteral("tar.gz")
                || packageFormat == QStringLiteral("tar.xz");
            const bool formatAllowed = windowsBuild
                ? (packageFormat == QStringLiteral("zip")
                   || ((packageFormat == QStringLiteral("executable") || windowsArchive) && !executablePath.isEmpty()))
                    && (executablePath.isEmpty()
                        || executablePath.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive))
                : (packageFormat == QStringLiteral("tar.gz")
                    || packageFormat == QStringLiteral("tar.xz")
                    || packageFormat == QStringLiteral("zip")
                    || packageFormat == QStringLiteral("appimage")
                    || packageFormat == QStringLiteral("executable")
                    || packageFormat == QStringLiteral("flatpak"));
            // A Linux build published only as a Flatpak bundle: installed for
            // the player alone with "flatpak install --user" and started with
            // "flatpak run <flatpakAppId>", so it names the app, not a program.
            const bool flatpakBuild = packageFormat == QStringLiteral("flatpak");
            const QString flatpakAppId = rule.value(QStringLiteral("flatpakAppId")).toString();
            // "folderLinks": links in a Linux download made as real links
            // to its folders (paths in the archive, at most 4), for the one
            // launcher whose compiler needs them (Harvest Moon); see
            // ArchiveExtractor::extractArchive.
            QStringList folderLinks;
            bool badFolderLinks = false;
            if (rule.contains(QStringLiteral("folderLinks"))) {
                const QJsonArray links = rule.value(QStringLiteral("folderLinks")).toArray();
                badFolderLinks = system != QStringLiteral("linux") || links.isEmpty() || links.size() > 4
                    || (packageFormat != QStringLiteral("tar.gz") && packageFormat != QStringLiteral("tar.xz"));
                for (const QJsonValue &link : links) {
                    const QString path = link.toString();
                    if (!validRelativePath(path, 8))
                        badFolderLinks = true;
                    folderLinks.append(path);
                }
            }
            if (badFolderLinks || architecture.isEmpty() || regexText.isEmpty() || !regex.isValid()
                || (executablePath.trimmed().isEmpty() && !windowsBuild && !flatpakBuild)
                // executablePath on a Flatpak build: the bundle inside a zip download.
                || (flatpakBuild && ((!executablePath.isEmpty()
                                      && !executablePath.endsWith(QStringLiteral(".flatpak"), Qt::CaseInsensitive))
                                     || !validFlatpakAppId(flatpakAppId)))
                || (!flatpakBuild && rule.contains(QStringLiteral("flatpakAppId")))
                || unsafeExecutablePath || !formatAllowed) {
                return fail(QStringLiteral("A project contains an invalid build rule."));
            }

            buildRulesByKey.insert(system + QLatin1Char('-') + architecture, QVariantMap{
                {QStringLiteral("system"), system},
                {QStringLiteral("architecture"), architecture},
                {QStringLiteral("assetNameRegex"), regexText},
                {QStringLiteral("packageFormat"), packageFormat},
                {QStringLiteral("executablePath"), executablePath},
                {QStringLiteral("flatpakAppId"), flatpakAppId},
                {QStringLiteral("folderLinks"), folderLinks}
            });
        }

        QVariantMap launchRecipe{{QStringLiteral("method"), QStringLiteral("manual")}};
        if (object.contains(QStringLiteral("launch"))
            && (!object.value(QStringLiteral("launch")).isObject()
                || !parseLaunchRecipe(object.value(QStringLiteral("launch")).toObject(), &launchRecipe))) {
            return fail(QStringLiteral("A project contains an invalid launch recipe."));
        }
        // "gameProcess": the program the launcher starts the game as, when
        // the launcher itself closes (Brawl Recompiled's brawl-engine).
        // RecompStation waits for it before it takes the controller back.
        if (object.value(QStringLiteral("launch")).toObject().contains(QStringLiteral("gameProcess"))) {
            static const QRegularExpression processName(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9 ._-]{0,63}$"));
            const QString gameProcess = object.value(QStringLiteral("launch")).toObject()
                                            .value(QStringLiteral("gameProcess")).toString();
            if (!processName.match(gameProcess).hasMatch())
                return fail(QStringLiteral("A project contains an invalid launch recipe."));
            launchRecipe.insert(QStringLiteral("gameProcess"), gameProcess);
        }
        // "menuEntries": .desktop files the launcher adds to the Linux
        // application menu, removed on uninstall (LaunchPreparer).
        if (object.value(QStringLiteral("launch")).toObject().contains(QStringLiteral("menuEntries"))) {
            static const QRegularExpression entryName(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._-]{0,63}\\.desktop$"));
            const QJsonArray entries = object.value(QStringLiteral("launch")).toObject()
                                           .value(QStringLiteral("menuEntries")).toArray();
            QStringList names;
            for (const QJsonValue &entry : entries) {
                if (!entryName.match(entry.toString()).hasMatch())
                    return fail(QStringLiteral("A project contains an invalid launch recipe."));
                names.append(entry.toString());
            }
            if (names.isEmpty() || names.size() > 3)
                return fail(QStringLiteral("A project contains an invalid launch recipe."));
            launchRecipe.insert(QStringLiteral("menuEntries"), names);
        }
        if (object.value(QStringLiteral("launch")).toObject().contains(QStringLiteral("beforeUninstall"))) {
            QVariantMap cleanup;
            if (!parseBeforeUninstall(object.value(QStringLiteral("launch")).toObject()
                                          .value(QStringLiteral("beforeUninstall")), &cleanup))
                return fail(QStringLiteral("A project contains an invalid launch recipe."));
            launchRecipe.insert(QStringLiteral("beforeUninstall"), cleanup);
        }
        if (object.value(QStringLiteral("launch")).toObject().contains(QStringLiteral("bios"))) {
            QVariantMap bios;
            if (launchRecipe.value(QStringLiteral("method")) == QStringLiteral("recomplauncher")
                || !parseBios(object.value(QStringLiteral("launch")).toObject().value(QStringLiteral("bios")), &bios))
                return fail(QStringLiteral("A project contains an invalid launch recipe."));
            launchRecipe.insert(QStringLiteral("bios"), bios);
        }

        QVariantMap project;
        project.insert(QStringLiteral("id"), id);
        project.insert(QStringLiteral("name"), name);
        project.insert(QStringLiteral("platform"), platform);
        // "alsoPlatforms": other systems the same launcher plays (SR-Source:
        // Sonic Riders on GameCube and Zero Gravity on Wii). Installed once.
        QStringList alsoPlatforms;
        for (const QJsonValue &other : object.value(QStringLiteral("alsoPlatforms")).toArray()) {
            const QString otherPlatform = other.toString().trimmed();
            if (!platformPattern.match(otherPlatform).hasMatch() || otherPlatform == platform
                || alsoPlatforms.contains(otherPlatform))
                return fail(QStringLiteral("A project lists an invalid other system."));
            alsoPlatforms.append(otherPlatform);
        }
        if (!alsoPlatforms.isEmpty())
            project.insert(QStringLiteral("alsoPlatforms"), alsoPlatforms);
        project.insert(QStringLiteral("developmentStatus"), developmentStatus);
        // "needsWindows": its Windows launcher only works on Windows itself
        // (it builds the game with Windows tools, which fail through Wine),
        // so Linux doesn't offer it through Wine.
        const QJsonValue needsWindows = object.value(QStringLiteral("needsWindows"));
        if (!needsWindows.isUndefined() && !needsWindows.isBool())
            return fail(QStringLiteral("A project has an invalid needsWindows."));
        project.insert(QStringLiteral("needsWindows"), needsWindows.toBool());
        // "wineSettings": settings a Windows launcher needs only through Wine,
        // from a short fixed list (on or off). Through Wine, SDL's direct
        // controller access (HIDAPI) finds Wine's stand-in device and reads
        // nothing; turning it off makes the game use the usual Windows way.
        const QJsonValue wineSettings = object.value(QStringLiteral("wineSettings"));
        if (!wineSettings.isUndefined()) {
            static const QStringList allowed{QStringLiteral("SDL_JOYSTICK_HIDAPI"),
                                             QStringLiteral("SDL_JOYSTICK_RAWINPUT"),
                                             QStringLiteral("SDL_JOYSTICK_HIDAPI_XBOX")};
            if (!wineSettings.isObject())
                return fail(QStringLiteral("A project has invalid wineSettings."));
            QVariantMap settings;
            const QJsonObject settingsObject = wineSettings.toObject();
            for (auto it = settingsObject.begin(); it != settingsObject.end(); ++it) {
                const QString value = it.value().toString();
                if (!allowed.contains(it.key()) || (value != QStringLiteral("0") && value != QStringLiteral("1")))
                    return fail(QStringLiteral("A project has invalid wineSettings."));
                settings.insert(it.key(), value);
            }
            if (!settings.isEmpty())
                project.insert(QStringLiteral("wineSettings"), settings);
        }
        project.insert(QStringLiteral("gameTitles"), gameTitles);
        project.insert(QStringLiteral("repositoryOwner"), owner);
        project.insert(QStringLiteral("repositoryName"), repository);
        project.insert(QStringLiteral("romRequirements"),
                       object.value(QStringLiteral("romRequirements")).toString());
        // The short name Game Details shows ("Banjo-Tooie (USA) ROM").
        project.insert(QStringLiteral("romFile"),
                       object.value(QStringLiteral("romFile")).toString().left(120));
        // Where the launcher keeps saves in its own folder, so uninstalling
        // can keep them alone: paths, a trailing / for a whole folder, * and
        // ? within one folder level.
        QStringList saveFiles;
        const QJsonValue saveFilesValue = object.value(QStringLiteral("saveFiles"));
        if (!saveFilesValue.isUndefined()) {
            if (!saveFilesValue.isArray() || saveFilesValue.toArray().size() > 16)
                return fail(QStringLiteral("A project has invalid saveFiles."));
            for (const QJsonValue &value : saveFilesValue.toArray()) {
                const QString path = value.toString();
                if (!value.isString() || path.isEmpty() || path.size() > 200 || path.startsWith(QLatin1Char('/'))
                    || path.contains(QStringLiteral("..")) || path.contains(QLatin1Char('\\'))
                    || path.contains(QLatin1Char(':')))
                    return fail(QStringLiteral("A project has invalid saveFiles."));
                saveFiles << path;
            }
        }
        project.insert(QStringLiteral("saveFiles"), saveFiles);
        // The launcher builds (compiles) the game on its first start, which
        // takes a while and a lot of the computer: installing asks first.
        project.insert(QStringLiteral("buildsOnFirstStart"),
                       object.value(QStringLiteral("buildsOnFirstStart")).toBool(false));
        // Where a build of the launcher keeps its saves outside its own
        // folder (its saves are then never in it): "~/…" on Linux,
        // "%APPDATA%\\…" or "%LOCALAPPDATA%\\…" on Windows.
        QVariantMap savesOutside;
        const QJsonValue outsideValue = object.value(QStringLiteral("savesOutsideFolder"));
        if (!outsideValue.isUndefined()) {
            if (!outsideValue.isObject())
                return fail(QStringLiteral("A project has invalid savesOutsideFolder."));
            const QJsonObject outside = outsideValue.toObject();
            for (auto it = outside.begin(); it != outside.end(); ++it) {
                const QString where = it.value().toString();
                const bool linuxPath = it.key().startsWith(QStringLiteral("linux-")) && where.startsWith(QStringLiteral("~/"));
                const bool windowsPath = it.key().startsWith(QStringLiteral("windows-"))
                    && (where.startsWith(QStringLiteral("%APPDATA%\\")) || where.startsWith(QStringLiteral("%LOCALAPPDATA%\\")));
                if (!it.value().isString() || where.size() > 200 || where.contains(QStringLiteral(".."))
                    || !(linuxPath || windowsPath))
                    return fail(QStringLiteral("A project has invalid savesOutsideFolder."));
                savesOutside.insert(it.key(), where);
            }
        }
        project.insert(QStringLiteral("savesOutsideFolder"), savesOutside);
        project.insert(QStringLiteral("builds"), buildRulesByKey);
        project.insert(QStringLiteral("launch"), launchRecipe);
        // Projects that publish only pre-releases.
        project.insert(QStringLiteral("includePrereleases"),
                       object.value(QStringLiteral("includePrereleases")).toBool(false));
        project.insert(QStringLiteral("tool"), tool);
        // The tool project this launcher needs installed beside it.
        project.insert(QStringLiteral("toolchain"), toolchain);
        parsedProjects.append(project);
        projectIds.insert(id);
    }

    // Every toolchain a launcher names must be a tool in the catalog.
    QSet<QString> tools;
    for (const QVariant &entry : std::as_const(parsedProjects)) {
        if (entry.toMap().value(QStringLiteral("tool")).toBool())
            tools.insert(entry.toMap().value(QStringLiteral("id")).toString());
    }
    for (const QVariant &entry : std::as_const(parsedProjects)) {
        const QString toolchain = entry.toMap().value(QStringLiteral("toolchain")).toString();
        if (!toolchain.isEmpty() && !tools.contains(toolchain))
            return fail(QStringLiteral("A project names a toolchain the catalog doesn't have."));
    }

    *projects = parsedProjects;
    if (errorMessage)
        errorMessage->clear();
    return true;
}
