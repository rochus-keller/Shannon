#ifndef SHNRENDERER_H
#define SHNRENDERER_H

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

#include "ShnEventQueue.h"
#include <QString>

namespace Shn
{
    class SynthSet;
    class Sequencer;
    class WavWriter;
    struct SoundSettings;

    struct OfflineRenderResult
    {
        qint64 frames, peakFrame;
        float peak;
        double sumSquares;
        QString error;
        bool cancelled;
        OfflineRenderResult():frames(0),peakFrame(0),peak(0),
            sumSquares(0),cancelled(false) {}
    };

    typedef bool (*OfflineProgress)(void*, qint64, qint64);
    bool renderOfflineWav(Sequencer*, SynthSet*, const SoundSettings&, EventQueue*,
                         quint32 startTick, int sampleRate, bool runToEnd,
                         qint64 maxFrames, qint64 progressFrames, bool renderTail,
                         WavWriter*, OfflineProgress, void*, OfflineRenderResult&);

    class Renderer
    {
    public:
        Renderer(SynthSet*, EventQueue*, int ppq = 480);
        void render(float* out, int frames);
        void reset();
        void setStartTick(quint32 t);
        void setPaused(bool on) { d_paused = on; }
        bool isPaused() const { return d_paused; }
        bool hasEnded() const { return d_ended.loadAcquire() != 0; }
        quint32 currentTick() const { return quint32(d_now.loadAcquire()); }
        double ticksPerSecond() const;
    private:
        void dispatch(const Event&);
        SynthSet* d_synths;
        EventQueue* d_queue;
        double d_tick, d_ticksPerSample;
        int d_ppq;
        QAtomicInt d_now, d_ended;
        volatile bool d_paused;
    };
}

#endif // SHNRENDERER_H
