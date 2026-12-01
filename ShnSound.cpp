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

#include "ShnSound.h"
#include "ShnSynth.h"
#include "ShnSequencer.h"
#include <QSettings>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QtEndian>
using namespace Shn;

void SoundSettings::read(QSettings& s, bool readMaster, bool readExportGainDb)
{
    fonts.clear();
    const bool hasFonts = s.contains("Fonts/size");
    const int nf = s.beginReadArray("Fonts");
    for( int i = 0; i < nf; i++ )
    {
        s.setArrayIndex(i);
        const QString path = s.value("Path").toString();
        if( !path.isEmpty() )
            fonts.append(path);
    }
    s.endArray();
    if( !hasFonts )
    {
        const QString gm = s.value("GmFont").toString();
        const QString piano = s.value("PianoFont").toString();
        if( !gm.isEmpty() )
            fonts.append(gm);
        if( !piano.isEmpty() )
            fonts.append(piano);
    }
    sounds.clear();
    const int ns = s.beginReadArray("Sounds");
    for( int i = 0; i < ns; i++ )
    {
        s.setArrayIndex(i);
        SoundChoice choice;
        choice.font = s.value("Font").toString();
        choice.sound = s.value("Sound").toString();
        const QString voice = s.value("Voice").toString();
        if( !voice.isEmpty() )
            sounds[voice] = choice;
    }
    s.endArray();
    if( readMaster )
        master = s.value("Master", 1.0).toFloat();
    if( readExportGainDb )
        exportGainDb = s.value("ExportGainDb", 0.0).toFloat();
    room = s.value("Room", 0.5).toFloat();
    damp = s.value("Damp", 0.5).toFloat();
    wet = s.value("Wet", 0.3).toFloat();
    width = s.value("Width", 1.0).toFloat();
    lookahead = s.value("Lookahead", 250).toInt();
    strips.clear();
    const int n = s.beginReadArray("Strips");
    for( int i = 0; i < n; i++ )
    {
        s.setArrayIndex(i);
        Strip st;
        st.gain = s.value("Gain", 1.0).toFloat();
        st.pan = s.value("Pan", 0.0).toFloat();
        st.send = s.value("Send", 1.0).toFloat();
        st.mute = s.value("Mute", false).toBool();
        strips[s.value("Voice").toString()] = st;
    }
    s.endArray();
}

void SoundSettings::write(QSettings& s, bool writeExportGainDb) const
{
    s.remove("GmFont");
    s.remove("PianoFont");
    s.beginWriteArray("Fonts", fonts.size());
    for( int i = 0; i < fonts.size(); i++ )
    {
        s.setArrayIndex(i);
        s.setValue("Path", fonts[i]);
    }
    s.endArray();
    s.beginWriteArray("Sounds", sounds.size());
    QMap<QString,SoundChoice>::const_iterator si;
    int sk = 0;
    for( si = sounds.begin(); si != sounds.end(); ++si, sk++ )
    {
        s.setArrayIndex(sk);
        s.setValue("Voice", si.key());
        s.setValue("Font", si.value().font);
        s.setValue("Sound", si.value().sound);
    }
    s.endArray();
    s.setValue("Room", room);
    s.setValue("Damp", damp);
    s.setValue("Wet", wet);
    s.setValue("Width", width);
    if( writeExportGainDb )
        s.setValue("ExportGainDb", exportGainDb);
    s.setValue("Lookahead", lookahead);
    s.beginWriteArray("Strips", strips.size());
    QMap<QString,Strip>::const_iterator i;
    int k = 0;
    for( i = strips.begin(); i != strips.end(); ++i, k++ )
    {
        s.setArrayIndex(k);
        s.setValue("Voice", i.key());
        s.setValue("Gain", i.value().gain);
        s.setValue("Pan", i.value().pan);
        s.setValue("Send", i.value().send);
        s.setValue("Mute", i.value().mute);
    }
    s.endArray();
}

SoundSettings SoundSettings::global()
{
    SoundSettings res;
    QSettings s;
    s.beginGroup("Sound");
    res.read(s);
    s.endGroup();
    return res;
}

void SoundSettings::saveGlobal() const
{
    QSettings s;
    s.beginGroup("Sound");
    s.setValue("Master", master);
    s.remove("ExportGainDb");
    write(s, false);
    s.endGroup();
}

void SoundSettings::applyReverbTo(Synth* y) const
{
    if( y == 0 )
        return;
    Reverb& r = y->reverb();
    r.setRoomSize(room);
    r.setDamp(damp);
    r.setWet(wet);
    r.setWidth(width);
}

void SoundSettings::applyTo(Synth* y) const
{
    if( y == 0 )
        return;
    y->setMasterGain(master);
    applyReverbTo(y);
}

void SoundSettings::applyReverbTo(SynthSet* set) const
{
    if( set == 0 )
        return;
    for( int i = 0; i < set->count(); i++ )
    {
        Reverb& r = set->reverb(i);
        r.setRoomSize(room);
        r.setDamp(damp);
        r.setWet(wet);
        r.setWidth(width);
    }
}

void SoundSettings::applyTo(SynthSet* set) const
{
    if( set == 0 )
        return;
    set->setMasterGain(master);
    applyReverbTo(set);
}

void Shn::applyStrips(const SoundSettings& settings, const Sequencer& seq, SynthSet* set)
{
    if( set == 0 )
        return;
    const QList<Sequencer::SoundRequest> requests = seq.soundRequests();
    for( int i = 0; i < requests.size(); i++ )
    {
        const Sequencer::SoundRequest& req = requests[i];
        Synth* y = set->synth(req.fontIndex);
        if( y == 0 )
            continue;
        const SoundSettings::Strip strip = settings.strip(req.voice);
        y->setChannelGain(req.channel, strip.gain);
        y->setChannelPan(req.channel, strip.pan);
        y->setChannelSend(req.channel, strip.send);
        y->setChannelMute(req.channel, strip.mute);
    }
}

bool SoundIndex::appendFont(const QString& path, const QByteArray& bytes)
{
    if( bytes.size() < 12 || bytes.mid(0, 4) != "RIFF" || bytes.mid(8, 4) != "sfbk" )
        return false;
    SoundFontInfo info;
    info.path = path;
    info.name = QFileInfo(path).fileName();
    if( info.name.isEmpty() )
        info.name = path;
    const uchar* data = reinterpret_cast<const uchar*>(bytes.constData());
    const quint32 size = qFromLittleEndian<quint32>(data + 4) + 8;
    if( size > quint32(bytes.size()) )
        return false;
    QByteArray phdr;
    int pos = 12;
    while( pos + 8 <= int(size) )
    {
        const quint32 chunkSize = qFromLittleEndian<quint32>(data + pos + 4);
        const int body = pos + 8;
        const int end = body + int(chunkSize);
        if( end > int(size) )
            return false;
        if( bytes.mid(pos, 4) == "LIST" && chunkSize >= 4 && bytes.mid(body, 4) == "pdta" )
        {
            int sub = body + 4;
            while( sub + 8 <= end )
            {
                const quint32 subSize = qFromLittleEndian<quint32>(data + sub + 4);
                const int subBody = sub + 8;
                if( subBody + int(subSize) > end )
                    return false;
                if( bytes.mid(sub, 4) == "phdr" )
                    phdr = bytes.mid(subBody, int(subSize));
                sub = subBody + int(subSize) + (subSize & 1);
            }
        }
        pos = end + (chunkSize & 1);
    }
    if( phdr.isEmpty() || phdr.size() % 38 )
        return false;
    QMap<int,bool> gmPrograms;
    for( int i = 0; i + 38 <= phdr.size(); i += 38 )
    {
        const QByteArray rawName = phdr.mid(i, 20);
        const int zero = rawName.indexOf('\0');
        SoundPreset preset;
        preset.name = QString::fromLatin1(zero < 0 ? rawName : rawName.left(zero)).trimmed();
        preset.program = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(phdr.constData() + i + 20));
        preset.bank = qFromLittleEndian<quint16>(reinterpret_cast<const uchar*>(phdr.constData() + i + 22));
        if( preset.name == "EOP" )
            continue;
        info.presets.append(preset);
        if( preset.bank == 0 )
            gmPrograms[preset.program] = true;
    }
    info.generalMidi = gmPrograms.size() >= 120;
    d_fonts.append(info);
    return true;
}

bool SoundIndex::load(const QStringList& paths, QStringList* warnings)
{
    d_fonts.clear();
    QFile builtin(":/sounds/Velocity_Grand_Piano.sf3");
    if( !builtin.open(QIODevice::ReadOnly) || !appendFont("Default", builtin.readAll()) )
        return false;
    for( int i = 0; i < paths.size(); i++ )
    {
        QFile f(paths[i]);
        if( !f.open(QIODevice::ReadOnly) || !appendFont(paths[i], f.readAll()) )
        {
            if( warnings )
                warnings->append(QString("cannot read soundfont %1").arg(paths[i]));
        }
    }
    return true;
}

const SoundFontInfo* SoundIndex::font(int index) const
{
    return index >= 0 && index < d_fonts.size() ? &d_fonts[index] : 0;
}

int SoundIndex::generalMidiFont() const
{
    for( int i = 1; i < d_fonts.size(); i++ )
        if( d_fonts[i].generalMidi )
            return i;
    return -1;
}

int SoundIndex::findFont(const QString& name) const
{
    for( int i = 1; i < d_fonts.size(); i++ )
        if( d_fonts[i].name.compare(name, Qt::CaseInsensitive) == 0 )
            return i;
    if( name.compare("Default", Qt::CaseInsensitive) == 0 )
        return 0;
    return -1;
}

int SoundIndex::findPreset(int fontIndex, const QString& name) const
{
    const SoundFontInfo* f = font(fontIndex);
    if( f == 0 )
        return -1;
    const QString sought = name.trimmed();
    for( int i = 0; i < f->presets.size(); i++ )
        if( f->presets[i].name.trimmed().compare(sought, Qt::CaseInsensitive) == 0 )
            return i;
    return -1;
}
