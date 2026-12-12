#ifndef SHNMIXER_H
#define SHNMIXER_H

/*
* Copyright 2026 Rochus Keller <mailto:me@rochus-keller.ch>
*
* This file is part of the Shannon algorithmic composition environment.
*
* The following is the license that applies to this copy of the
* file. For a license to use the file under conditions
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

#include <QWidget>
#include "ShnSound.h"

class QSlider;
class QDial;
class QLabel;
class QProgressBar;
class QCheckBox;
class QGridLayout;

namespace Shn
{
    class SynthSet;
    class Sequencer;

    class Mixer : public QWidget
    {
        Q_OBJECT
    public:
        explicit Mixer(SynthSet*, Sequencer*, SoundSettings*, QWidget* parent = 0);
        void setMaster(float g);
        float master() const;
        void refresh();
        void sync();

    signals:
        void masterChanged(float);
        void changed();

    protected slots:
        void onGain(int);
        void onPan(int);
        void onSend(int);
        void onMute(bool);
        void onMaster(int);
        void onReverb(int);
        void onShowAll(bool);
        void onTimer();

    protected:
        enum { Slots = 16 };
        struct Strip
        {
            QLabel* name;
            QCheckBox* mute;
            QSlider* send, *gain;
            QDial* pan;
            QProgressBar* level;
            QLabel* num;
            QString voice;
            Strip():name(0),mute(0),send(0),gain(0),pan(0),level(0),num(0) {}
            void setVisible(bool);
        };
        QSlider* slider(Qt::Orientation, int min, int max, int val, int slot, const char* method);
        int font(int slot) const;
        Synth* synth(int slot) const;
        void apply(int slot);
        void store(int slot);
        void build(int slot);

    private:
        SynthSet* d_synths;
        Sequencer* d_seq;
        SoundSettings* d_set;
        QGridLayout* d_grid;
        Strip d_strips[Slots];
        QSlider* d_room, *d_damp, *d_wet, *d_width, *d_master;
        QCheckBox* d_showAll;
        bool d_updating;
    };
}

#endif // SHNMIXER_H
