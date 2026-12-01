#ifndef SHNSYNTH_H
#define SHNSYNTH_H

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

#include "ShnEvent.h"
#include "ShnReverb.h"
#include <QString>
#include <QStringList>
#include <QList>
#include <QVector>
#include <QByteArray>

struct tsf;

namespace Shn
{
    class Synth
    {
    public:
        enum { Channels = 16, MaxBlock = 256 };
        Synth();
        ~Synth();
        bool load(const QString& sf2Path, int sampleRate);
        bool loadMemory(const QByteArray& data, int sampleRate);
        bool isLoaded() const { return d_tsf != 0; }
        bool isQuiet() const { return d_quiet; }
        int sampleRate() const { return d_rate; }
        void dispatch(const Event&);
        void render(float* out, int frames);
        void allSoundOff();
        void reset();

        void setChannelGain(int ch, float g) { d_gain[ch & 0xf] = g; }
        void setChannelPan(int ch, float p) { d_pan[ch & 0xf] = p; }
        void setChannelSend(int ch, float s) { d_sendTrim[ch & 0xf] = s; }
        void setChannelMute(int ch, bool on) { d_mute[ch & 0xf] = on; }
        void setMasterGain(float g) { d_master = g; }
        float channelGain(int ch) const { return d_gain[ch & 0xf]; }
        float channelPan(int ch) const { return d_pan[ch & 0xf]; }
        float channelSend(int ch) const { return d_sendTrim[ch & 0xf]; }
        bool channelMute(int ch) const { return d_mute[ch & 0xf]; }
        float masterGain() const { return d_master; }
        float channelLevel(int ch); // peak since last call
        QString presetName(int ch) const;
        Reverb& reverb() { return d_reverb; }
    private:
        void renderBlock(float* out, int frames);
        void freeVoices(int ch, int key);
        tsf* d_tsf;
        int d_rate;
        float d_gain[Channels], d_pan[Channels], d_sendTrim[Channels], d_ccSend[Channels];
        float d_level[Channels];
        bool d_mute[Channels], d_soft[Channels];
        int d_bank[Channels];
        float d_master;
        bool d_quiet;
        QVector<float> d_chanBuf, d_sendBuf;
        Reverb d_reverb;
    };

    class SynthSet
    {
    public:
        SynthSet();
        ~SynthSet();
        bool load(const QStringList& fonts, int sampleRate, QStringList* warnings = 0);
        void clear();
        bool isLoaded() const { return d_default.isLoaded(); }
        int count() const { return d_synths.size(); }
        Synth* synth(int font) const;
        void dispatch(const Event&);
        void render(float* out, int frames);
        void allSoundOff();
        void reset();
        void setMasterGain(float gain);
        float masterGain() const { return d_master; }
        float channelLevel(int font, int channel);
        Reverb& reverb(int font);
    private:
        Synth d_default;
        QList<Synth*> d_synths;
        QVector<float> d_buffer;
        float d_master;
    };
}

#endif // SHNSYNTH_H
