#ifndef SHNSOUND_H
#define SHNSOUND_H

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

#include <QString>
#include <QMap>
#include <QStringList>
#include <QList>

class QSettings;

namespace Shn
{
    class Synth;
    class SynthSet;
    class Sequencer;

    struct SoundSettings
    {
        struct SoundChoice
        {
            QString font, sound;
        };
        struct Strip
        {
            float gain, pan, send;
            bool mute;
            Strip():gain(1.0f),pan(0.0f),send(1.0f),mute(false) {}
        };
        QStringList fonts;
        QMap<QString,SoundChoice> sounds;
        float master, room, damp, wet, width, exportGainDb;
        int lookahead; // ms
        QMap<QString,Strip> strips; // by voice name
        SoundSettings():master(1.0f),room(0.5f),damp(0.5f),wet(0.3f),width(1.0f),exportGainDb(0.0f),lookahead(250) {}

        void read(QSettings&, bool readMaster = true, bool readExportGainDb = false);
        void write(QSettings&, bool writeExportGainDb = true) const;
        static SoundSettings global();
        void saveGlobal() const;
        void applyReverbTo(Synth*) const;
        void applyReverbTo(SynthSet*) const;
        void applyTo(Synth*) const; // master and reverb
        void applyTo(SynthSet*) const;
        Strip strip(const QString& voice) const { return strips.value(voice); }
    };

    struct SoundPreset
    {
        QString name;
        int bank, program;
        SoundPreset():bank(0),program(0) {}
    };

    struct SoundFontInfo
    {
        QString path, name;
        QList<SoundPreset> presets;
        bool generalMidi;
        SoundFontInfo():generalMidi(false) {}
    };

    class SoundIndex
    {
    public:
        bool load(const QStringList& paths, QStringList* warnings = 0);
        int count() const { return d_fonts.size(); }
        const SoundFontInfo* font(int index) const;
        int generalMidiFont() const;
        int findFont(const QString& name) const;
        int findPreset(int font, const QString& name) const;
    private:
        bool appendFont(const QString& path, const QByteArray& bytes);
        QList<SoundFontInfo> d_fonts;
    };

    void applyStrips(const SoundSettings&, const Sequencer&, SynthSet*);
}

#endif // SHNSOUND_H
