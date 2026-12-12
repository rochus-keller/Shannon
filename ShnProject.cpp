/*
* Copyright 2026 Rochus Keller <mailto:me@rochus-keller.ch>
*
* This file is part of the Shannon algorithmic composition environment.
*
* The following is the license that applies to this copy of the
* application. For a license to use the application under conditions
* other than those described here, please email to me@rochus-keller.ch.
*
* GNU General Public License Usage
* This file may be used under the terms of the GNU General Public
* License (GPL) versions 2.0 or 3.0 as published by the Free Software
* Foundation and appearing in the file LICENSE.GPL included in
* the packaging of this file. Please review the following information
* to ensure GNU General Public Licensing requirements will be met:
* http://www.fsf.org/licensing/licenses/info/GPLv2.html and
* http://www.gnu.org/copyleft/gpl.html.
*/

// Adopted from LnProject

#include "ShnProject.h"
#include "KanParser2.h"
#include "KanLexer.h"
#include "ShnReader.h"
#include <QBuffer>
#include <QDir>
#include <QtDebug>
#include <QSettings>
#include <QCoreApplication>
using namespace Shn;
using namespace Kan;

Project::Project(QObject *parent) : QObject(parent),d_seed(1),d_midiPort(-2),d_dirty(false)
{
}

Project::~Project()
{
    clearModules();
}

void Project::clear()
{
    clearModules();
    d_filePath.clear();
    d_files.clear();
    d_list.clear();
    d_params.clear();
    d_main.clear();
    d_workingDir.clear();
    d_buildDir.clear();
    d_seed = 1;
    d_midiPort = -2;
    d_sound = SoundSettings();
}

void Project::createNew()
{
    clear();
    const SoundSettings g = SoundSettings::global();
    d_sound = g;
    d_dirty = false;
    emit sigModified(d_dirty);
    emit sigRenamed();
}

bool Project::initializeFromDir(const QDir& dir, bool recursive)
{
    clear();
    d_dirty = false;

    QStringList files = findFiles(dir, recursive);
    foreach( const QString& filePath, files )
        addFile(filePath);
    emit sigRenamed();
    return true;
}

void Project::setMain(const QByteArray& m)
{
    d_main = m;
    touch();
}

QString Project::resolve(const QString& path) const
{
    if( path.isEmpty() )
        return path;
    QString res = path;
    res.replace("%PRODIR%", QFileInfo(d_filePath).absolutePath());
    return res;
}

QString Project::getWorkingDir(bool resolved) const
{
    if( !resolved )
        return d_workingDir;
    if( d_workingDir.isEmpty() )
    {
        if( !d_filePath.isEmpty() )
            return QFileInfo(d_filePath).dir().path();
        else
            return QCoreApplication::applicationDirPath();
    }else
        return resolve(d_workingDir);
}

void Project::setWorkingDir(const QString& wd)
{
    d_workingDir = wd;
    touch();
}

QString Project::getBuildDir(bool resolved) const
{
    if( !resolved )
        return d_buildDir;
    if( d_buildDir.isEmpty() )
        return QDir(getWorkingDir(true)).absoluteFilePath("build");
    else
        return resolve(d_buildDir);
}

void Project::setBuildDir(const QString& bd)
{
    d_buildDir = bd;
    touch();
}

void Project::setSeed(quint32 s)
{
    if( s > 2147483645u )
        return;
    d_seed = s;
    touch();
}

void Project::setParams(const QStringList& p)
{
    d_params = p;
    touch();
}

QMap<QByteArray, QByteArray> Project::getParamMap() const
{
    QMap<QByteArray,QByteArray> res;
    foreach( const QString& p, d_params )
    {
        const QByteArray kv = p.trimmed().toUtf8();
        const int eq = kv.indexOf('=');
        if( eq > 0 )
            res[kv.left(eq).trimmed()] = kv.mid(eq + 1).trimmed();
    }
    return res;
}

QStringList Project::getFonts(bool resolved) const
{
    if( !resolved )
        return d_sound.fonts;
    QStringList result;
    const QString projectDir = QFileInfo(d_filePath).absolutePath();
    for( int i = 0; i < d_sound.fonts.size(); i++ )
    {
        const QString original = d_sound.fonts[i];
        const QString path = resolve(original);
        QString found;
        QFileInfo fi(path);
        if( fi.isAbsolute() && fi.isFile() )
            found = fi.absoluteFilePath();
        else
        {
            const QString relative = QDir(projectDir).absoluteFilePath(path);
            if( QFileInfo(relative).isFile() )
                found = QFileInfo(relative).absoluteFilePath();
            else
            {
                const QString basename = QDir(projectDir).absoluteFilePath(QFileInfo(path).fileName());
                if( QFileInfo(basename).isFile() )
                    found = QFileInfo(basename).absoluteFilePath();
            }
        }
        if( found.isEmpty() )
            qWarning("soundfont %s not found", qPrintable(original));
        else
            result.append(found);
    }
    return result;
}

void Project::setMidiPort(int p)
{
    d_midiPort = p;
    touch();
}

bool Project::addFile(const QString& filePath)
{
    if( d_files.contains(filePath) )
        return false;
    FileRef ref( new File() );
    ref->d_filePath = filePath;
    ref->d_name = QFileInfo(filePath).baseName().toUtf8();
    d_files.insert(filePath,ref);
    d_list.append(ref.data());
    touch();
    return true;
}

bool Project::removeFile(const QString& filePath)
{
    FileHash::iterator i = d_files.find(filePath);
    if( i == d_files.end() )
        return false;
    d_list.removeAll(i.value().data());
    d_files.erase(i);
    touch();
    return true;
}

Project::File* Project::findFile(const QString& file) const
{
    File* f = d_files.value(file).data();
    if( f == 0 )
        f = d_libs.value(file).data();
    if( f == 0 )
    {
        const QByteArray name = file.toUtf8();
        for( int i = 0; i < d_list.size(); i++ )
        {
            if( d_list[i]->d_name == name )
                return d_list[i];
        }
        FileHash::const_iterator j;
        for( j = d_libs.begin(); j != d_libs.end(); ++j )
        {
            if( j.value()->d_name == name )
                return j.value().data();
        }
    }
    return f;
}

Declaration* Project::findModule(const QByteArray& name) const
{
    return modules.value(name);
}

void Project::addError(const QString& file, const RowCol& pos, const QString& msg)
{
    errors << Error(msg, pos, file);
}

QStringList Project::findFiles(const QDir& dir, bool recursive)
{
    QStringList res;
    QStringList files;

    if( recursive )
    {
        files = dir.entryList( QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name );
        foreach( const QString& f, files )
            res += findFiles( QDir( dir.absoluteFilePath(f) ), recursive );
    }

    files = dir.entryList( QStringList() << "*.kan", QDir::Files, QDir::Name );
    foreach( const QString& f, files )
        res.append( dir.absoluteFilePath(f) );
    return res;
}

void Project::touch()
{
    if( !d_dirty )
    {
        d_dirty = true;
        emit sigModified(d_dirty);
    }
}

QString Project::s_libDir;

Project::FileList Project::getLibList() const
{
    // library modules imported by the project, in name order
    QMap<QByteArray,File*> sort;
    FileHash::const_iterator i;
    for( i = d_libs.begin(); i != d_libs.end(); ++i )
        sort[i.value()->d_name.toLower()] = i.value().data();
    return sort.values();
}

Project::File* Project::findLib(const QByteArray& name)
{
    const QString path = QDir( s_libDir.isEmpty() ? QString(":/runtime") : s_libDir ).
            absoluteFilePath(QString::fromUtf8(name) + ".kan");
    File* f = d_libs.value(path).data();
    if( f )
        return f;
    if( !QFileInfo(path).isFile() )
        return 0;
    FileRef ref(new File());
    ref->d_filePath = path;
    ref->d_name = name;
    ref->d_lib = true;
    d_libs.insert(path, ref);
    return ref.data();
}

Declaration* Project::loadModule(const Import& imp)
{
    if( modules.contains(imp.name) )
        return modules.value(imp.name);

    File* file = findFile(QString::fromUtf8(imp.name));
    if( file == 0 )
        file = findLib(imp.name);
    if( file == 0 )
    {
        QString importer;
        if( imp.importer )
            importer = imp.importer->data.value<ModuleData>().source;
        errors << Error("cannot find source file of imported module", imp.importedAt, importer);
        modules.insert(imp.name, 0);
        return 0;
    }

    class Lex : public Scanner2
    {
    public:
        Lexer lex;
        QString path;
        Token next() { return lex.nextToken(); }
        Token peek(int offset) { return lex.peekToken(offset); }
        QString source() const { return path; }
    };

    QBuffer buf;
    Lex lex;
    lex.path = file->d_filePath;
    if( !file->d_cache.isEmpty() )
    {
        buf.setData(file->d_cache);
        buf.open(QIODevice::ReadOnly);
        lex.lex.setStream(&buf, file->d_filePath);
    }else if( !lex.lex.setStream(file->d_filePath) )
    {
        errors << Error("cannot open file", RowCol(), file->d_filePath);
        modules.insert(imp.name, 0);
        return 0;
    }
    AstModel mdl;
    Parser2 p(&mdl,&lex);
    p.RunParser();
    Declaration* module = p.takeResult();
    modules.insert(imp.name, module); // before validation, against circular imports
    foreach( const Parser2::Error& e, p.errors )
        errors << Error(e.msg, e.pos, e.path);
    if( module == 0 )
        return 0;
    file->d_mod = module;
    if( !p.errors.isEmpty() )
    {
        module->validated = true;
        module->hasErrors = true;
        return module;
    }
    Validator2 v(&mdl, this, true);
    if( !v.validate(module) )
    {
        foreach( const Validator2::Error& e, v.errors )
            errors << Error(e.msg, e.pos, e.path);
        module->hasErrors = true;
    }else
        dependencyOrder << module; // imports are validated first, so this is dependency order
    xrefs.insert(module, v.takeXref());
    return module;
}

void Project::clearModules()
{
    errors.clear();
    dependencyOrder.clear();
    QHash<Declaration*,Xref>::const_iterator j;
    for( j = xrefs.begin(); j != xrefs.end(); ++j )
        Symbol::deleteAll(j.value().syms);
    xrefs.clear();
    QHash<QByteArray,Declaration*>::const_iterator i;
    for( i = modules.begin(); i != modules.end(); ++i )
        Declaration::deleteAll(i.value());
    modules.clear();
    for( int j = 0; j < d_list.size(); j++ )
        d_list[j]->d_mod = 0;
    d_libs.clear();
}

bool Project::parse(const QByteArray& module)
{
    // only this module and its imports
    clearModules();
    Import imp;
    imp.name = module;
    Declaration* m = loadModule(imp);
    emit sigReparsed();
    return m != 0 && !m->hasErrors && errors.isEmpty();
}

bool Project::parse()
{
    clearModules();

    int all = 0, ok = 0;
    for( int i = 0; i < d_list.size(); i++ )
    {
        Import imp;
        imp.name = d_list[i]->d_name;
        Declaration* module = loadModule(imp); // recursively compiles all imported files
        all++;
        if( module && !module->hasErrors )
            ok++;
    }

    emit sigReparsed();
    return all == ok;
}

bool Project::save()
{
    if( d_filePath.isEmpty() )
        return false;

    QDir dir = QFileInfo(d_filePath).dir();

    QString path = d_filePath;
    if( path.endsWith(".shn") )
    {
        QFileInfo info(path);
        path = info.absoluteDir().absoluteFilePath(info.completeBaseName() + ".shnpro");
        d_filePath = path;
    }
    QSettings out(path,QSettings::IniFormat);
    if( !out.isWritable() )
        return false;

    out.setValue("MainModule", d_main );
    out.setValue("WorkingDir", d_workingDir );
    out.setValue("BuildDir", d_buildDir );
    out.setValue("Seed", d_seed );
    out.setValue("Params", d_params );
    out.setValue("MidiPort", d_midiPort );
    out.remove("SoundFont");
    out.remove("PianoFont");
    out.beginGroup("Sound");
    out.remove("Master");
    d_sound.write(out);
    out.endGroup();

    out.beginWriteArray("Modules", d_list.size() );
    for( int i = 0; i < d_list.size(); i++ )
    {
        const QString absPath = d_list[i]->d_filePath;
        const QString relPath = dir.relativeFilePath( absPath );
        out.setArrayIndex(i);
        out.setValue("AbsPath", absPath );
        out.setValue("RelPath", relPath );
    }
    out.endArray();

    d_dirty = false;
    emit sigModified(d_dirty);
    return true;
}

static bool readShn(QIODevice& device, QSettings::SettingsMap& map)
{
    QFile* file = qobject_cast<QFile*>(&device);
    ShnReader reader(device, file ? file->fileName() : QString(), map);
    return reader.read();
}

static bool writeShn(QIODevice&, const QSettings::SettingsMap&)
{
    return false;
}

static QSettings::Format shnFormat()
{
    static const QSettings::Format format = QSettings::registerFormat("shn", readShn, writeShn);
    return format;
}

bool Project::loadFrom(const QString& filePath)
{
    clear();

    d_filePath = filePath;

    QDir dir = QFileInfo(d_filePath).dir();

    const bool shn = QFileInfo(d_filePath).suffix() == "shn";
    QSettings in(d_filePath, shn ? shnFormat() : QSettings::IniFormat);
    if( shn && in.status() != QSettings::NoError )
        return false;

    d_main = in.value("MainModule").toByteArray();
    d_workingDir = in.value("WorkingDir").toString();
    d_buildDir = in.value("BuildDir").toString();
    if( !in.contains("Seed") )
        d_seed = 1;
    else
    {
        const QString seedText = in.value("Seed").toString();
        bool ok = false;
        const uint seed = seedText.toUInt(&ok);
        if( !ok || seed > 2147483645u )
        {
            qWarning("%s: invalid Seed '%s', using 1", qPrintable(d_filePath),
                     qPrintable(seedText));
            d_seed = 1;
        }
        else
            d_seed = seed;
    }
    d_params = in.value("Params").toStringList();
    d_midiPort = in.value("MidiPort", -2).toInt();
    const bool hasFontArray = in.contains("Sound/Fonts/size");
    in.beginGroup("Sound");
    d_sound.read(in, false, true);
    in.endGroup();
    if( !hasFontArray )
    {
        d_sound.fonts.clear();
        const QString gm = in.value("SoundFont").toString();
        const QString piano = in.value("PianoFont").toString();
        if( !gm.isEmpty() )
            d_sound.fonts.append(gm);
        if( !piano.isEmpty() )
            d_sound.fonts.append(piano);
    }
    d_sound.master = SoundSettings::global().master;

    const int count = in.beginReadArray("Modules");
    for( int i = 0; i < count; i++ )
    {
        in.setArrayIndex(i);
        QString absPath = in.value("AbsPath").toString();
        const QString relPath = in.value("RelPath").toString();
        if( QFileInfo(absPath).exists() )
            addFile(absPath);
        else
        {
            absPath = dir.absoluteFilePath(relPath);
            QFileInfo info(absPath);
            if( info.exists() && info.isFile() )
                addFile(absPath);
            else
                qCritical() << "Could not open module" << relPath;
        }
    }
    in.endArray();

    d_dirty = false;
    emit sigModified(d_dirty);
    emit sigRenamed();
    return true;
}

bool Project::saveTo(const QString& filePath)
{
    d_filePath = filePath;
    const bool res = save();
    emit sigRenamed();
    return res;
}

Symbol* Project::findSymbolBySourcePos(const QString& file, quint32 line, quint16 col) const
{
    File* f = findFile(file);
    if( f == 0 || f->d_mod == 0 )
        return 0;
    Symbol* first = xrefs.value(f->d_mod).syms;
    Symbol* s = first;
    while( s )
    {
        if( s->decl && line == s->pos.d_row && col >= s->pos.d_col && col <= s->pos.d_col + s->len )
            return s;
        s = s->next;
        if( s == first )
            break;
    }
    return 0;
}

Symbol* Project::getSymbolsOfModule(Declaration* module) const
{
    return xrefs.value(module).syms;
}

Project::UsageByMod Project::getUsage(Declaration* d) const
{
    UsageByMod res;
    QHash<Declaration*,Xref>::const_iterator i;
    for( i = xrefs.begin(); i != xrefs.end(); ++i )
    {
        const SymList& syms = i.value().uses.value(d);
        if( !syms.isEmpty() )
            res << qMakePair(i.key(), syms);
    }
    return res;
}
