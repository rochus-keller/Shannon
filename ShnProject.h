#ifndef SHNPROJECT_H
#define SHNPROJECT_H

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

#include <QObject>
#include <QStringList>
#include <QExplicitlySharedDataPointer>
#include "ShnSound.h"
#include "KanValidator2.h"

class QDir;

namespace Shn
{
    using namespace Kan;
    class Project : public QObject, public Importer
    {
        Q_OBJECT
    public:
        struct Error {
            QString msg;
            RowCol pos;
            QString path;
            Error( const QString& m, const RowCol& pos, const QString& p):msg(m),pos(pos),path(p){}
        };

        struct File : public QSharedData
        {
            QString d_filePath;
            QByteArray d_name;
            QByteArray d_cache;
            Declaration* d_mod;
            bool d_lib; // standard library module, found in the library path, not part of the project
            File():d_mod(0),d_lib(false){}
        };
        typedef QExplicitlySharedDataPointer<File> FileRef;
        typedef QHash<QString,FileRef> FileHash; // FilePath -> File
        typedef QList<File*> FileList;

        explicit Project(QObject *parent = 0);
        ~Project();

        void clear();

        void createNew();
        bool initializeFromDir( const QDir&, bool recursive = false );
        bool loadFrom( const QString& filePath );
        bool save();
        bool saveTo(const QString& filePath );
        const QString& getProjectPath() const { return d_filePath; }
        bool isDirty() const { return d_dirty; }

        void setMain( const QByteArray& );
        const QByteArray& getMain() const { return d_main; }
        QString getWorkingDir(bool resolved = false) const;
        void setWorkingDir( const QString& );
        QString getBuildDir(bool resolved = false) const;
        void setBuildDir( const QString& );

        quint32 getSeed() const { return d_seed; }
        void setSeed(quint32);
        QStringList getParams() const { return d_params; }
        void setParams( const QStringList& );
        QMap<QByteArray,QByteArray> getParamMap() const;
        QStringList getFonts(bool resolved = false) const;
        int getMidiPort() const { return d_midiPort; }
        void setMidiPort(int);
        SoundSettings& sound() { return d_sound; } // call touch() after changes!
        const SoundSettings& sound() const { return d_sound; }
        void touchSound() { touch(); }

        bool addFile(const QString& filePath );
        bool removeFile( const QString& filePath );

        bool parse();
        bool parse(const QByteArray& module);

        const FileHash& getFiles() const { return d_files; }
        const FileList& getFileList() const { return d_list; }
        FileList getLibList() const;
        static void setLibraryPath(const QString& dir) { s_libDir = dir; }
        File* findFile( const QString& file ) const;
        Declaration* findModule( const QByteArray& name ) const;
        DeclList getDependencyOrder() const { return dependencyOrder; }

        typedef QList<QPair<Declaration*,SymList> > UsageByMod;
        Symbol* findSymbolBySourcePos(const QString& file, quint32 line, quint16 col) const;
        Symbol* getSymbolsOfModule(Declaration*) const;
        UsageByMod getUsage(Declaration*) const;

        const QList<Error>& getErrors() const {return errors; }
        void addError(const QString& file, const RowCol& pos, const QString& msg);
    signals:
        void sigModified(bool);
        void sigRenamed();
        void sigReparsed();
    protected:
        QStringList findFiles(const QDir& , bool recursive = false);
        void touch();
        Declaration* loadModule( const Import& imp );
        File* findLib(const QByteArray& name);
        void clearModules();
        QString resolve(const QString&) const;

    private:
        QHash<QByteArray,Declaration*> modules;
        QHash<Declaration*,Xref> xrefs;
        DeclList dependencyOrder;
        QList<Error> errors;
        FileHash d_files;
        FileList d_list;
        FileHash d_libs;
        static QString s_libDir; // default built in
        QString d_filePath;
        QStringList d_params; // key=value
        QString d_workingDir, d_buildDir;
        QByteArray d_main;
        quint32 d_seed;
        int d_midiPort; // -2 none, -1 virtual
        SoundSettings d_sound;
        bool d_dirty;
    };
}

Q_DECLARE_METATYPE(Shn::Project::File*)

#endif // SHNPROJECT_H
