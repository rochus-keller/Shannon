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

#include "ShnMixer.h"
#include "ShnSynth.h"
#include "ShnSequencer.h"
#include <QSlider>
#include <QVariant>
#include <QDial>
#include <QLabel>
#include <QProgressBar>
#include <QCheckBox>
#include <QGridLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QTimer>
#include <math.h>
using namespace Shn;

void Mixer::Strip::setVisible(bool on)
{
    if( name == 0 )
        return;
    name->setVisible(on);
    mute->setVisible(on);
    send->setVisible(on);
    gain->setVisible(on);
    pan->setVisible(on);
    level->setVisible(on);
    num->setVisible(on);
}

Mixer::Mixer(SynthSet* synths, Sequencer* seq, SoundSettings* set, QWidget* parent):
    QWidget(parent),d_synths(synths),d_seq(seq),d_set(set),d_updating(false)
{
    setWindowTitle(tr("Shannon Mixer"));
    QVBoxLayout* top = new QVBoxLayout(this);
    top->setContentsMargins(2, 2, 2, 2);

    QGroupBox* chans = new QGroupBox(tr("Voices"), this);
    d_grid = new QGridLayout(chans);
    d_grid->setHorizontalSpacing(4);
    d_grid->addWidget(new QLabel(tr("send"), chans), 2, 0);
    d_grid->addWidget(new QLabel(tr("pan"), chans), 3, 0);
    d_grid->addWidget(new QLabel(tr("gain"), chans), 4, 0);
    top->addWidget(chans);

    QHBoxLayout* bottom = new QHBoxLayout();
    QGroupBox* rev = new QGroupBox(tr("Reverb"), this);
    QFormLayout* rf = new QFormLayout(rev);

    d_room = slider(Qt::Horizontal, 0, 100, int(d_set->room * 100), -1, SLOT(onReverb(int)));
    d_damp = slider(Qt::Horizontal, 0, 100, int(d_set->damp * 100), -1, SLOT(onReverb(int)));
    d_wet = slider(Qt::Horizontal, 0, 100, int(d_set->wet * 100), -1, SLOT(onReverb(int)));
    d_width = slider(Qt::Horizontal, 0, 100, int(d_set->width * 100), -1, SLOT(onReverb(int)));

    rf->addRow(tr("room"), d_room);
    rf->addRow(tr("damp"), d_damp);
    rf->addRow(tr("wet"), d_wet);
    rf->addRow(tr("width"), d_width);
    bottom->addWidget(rev);

    QGroupBox* master = new QGroupBox(tr("Master"), this);
    QFormLayout* mf = new QFormLayout(master);
    const float masterGain = SoundSettings::global().master;
    d_master = slider(Qt::Horizontal, 0, 200, int(masterGain * 100), -1, SLOT(onMaster(int)));
    mf->addRow(tr("gain"), d_master);

    d_showAll = new QCheckBox(tr("show all channels"), master);
    connect(d_showAll, SIGNAL(toggled(bool)), this, SLOT(onShowAll(bool)));
    mf->addRow(d_showAll);
    bottom->addWidget(master);
    top->addLayout(bottom);
    top->addStretch();

    d_set->applyReverbTo(d_synths);
    if( d_synths )
        d_synths->setMasterGain(masterGain);

    QTimer* t = new QTimer(this);
    connect(t, SIGNAL(timeout()), this, SLOT(onTimer()));
    t->start(100);
    onTimer();
}

QSlider* Mixer::slider(Qt::Orientation o, int min, int max, int val, int slot, const char* method)
{
    QSlider* s = new QSlider(o, this);
    s->setRange(min, max);
    s->setValue(val);
    s->setProperty("slot", slot);
    if( o == Qt::Vertical )
        s->setMinimumHeight(80);
    connect(s, SIGNAL(valueChanged(int)), this, method);
    return s;
}

void Mixer::build(int slot)
{
    Strip& st = d_strips[slot];
    if( st.name )
        return;

    QWidget* chans = d_grid->parentWidget();
    const int col = slot + 1;
    st.name = new QLabel(chans);
    st.name->setAlignment(Qt::AlignCenter);
    st.name->setWordWrap(true);
    st.name->setMinimumWidth(48);
    st.name->setMaximumWidth(72);
    d_grid->addWidget(st.name, 0, col);

    st.mute = new QCheckBox(tr("mute"), chans);
    st.mute->setProperty("slot", slot);
    connect(st.mute, SIGNAL(toggled(bool)), this, SLOT(onMute(bool)));

    d_grid->addWidget(st.mute, 1, col);
    st.send = slider(Qt::Horizontal, 0, 200, 100, slot, SLOT(onSend(int)));
    d_grid->addWidget(st.send, 2, col);

    st.pan = new QDial(chans);
    st.pan->setRange(-100, 100);
    st.pan->setValue(0);
    st.pan->setFixedSize(32, 32);
    st.pan->setProperty("slot", slot);
    connect(st.pan, SIGNAL(valueChanged(int)), this, SLOT(onPan(int)));

    d_grid->addWidget(st.pan, 3, col, Qt::AlignCenter);
    QHBoxLayout* strip = new QHBoxLayout();
    st.gain = slider(Qt::Vertical, 0, 200, 100, slot, SLOT(onGain(int)));
    strip->addWidget(st.gain);
    st.level = new QProgressBar(chans);
    st.level->setOrientation(Qt::Vertical);
    st.level->setRange(0, 60);
    st.level->setTextVisible(false);
    st.level->setFixedWidth(6);
    strip->addWidget(st.level);
    d_grid->addLayout(strip, 4, col);

    st.num = new QLabel(QString::number(slot + 1), chans);
    st.num->setToolTip(tr("channel"));
    d_grid->addWidget(st.num, 5, col, Qt::AlignCenter);
}

void Mixer::apply(int slot)
{
    Strip& st = d_strips[slot];
    Synth* y = synth(slot);
    if( y == 0 || st.name == 0 )
        return;

    const SoundSettings::Strip v = d_set->strip(st.voice);
    d_updating = true;
    st.gain->setValue(int(v.gain * 100));
    st.pan->setValue(int(v.pan * 100));
    st.send->setValue(int(v.send * 100));
    st.mute->setChecked(v.mute);
    d_updating = false;

    const int ch = slot;
    y->setChannelGain(ch, v.gain);
    y->setChannelPan(ch, v.pan);
    y->setChannelSend(ch, v.send);
    y->setChannelMute(ch, v.mute);
}

void Mixer::store(int slot)
{
    Strip& st = d_strips[slot];
    if( st.voice.isEmpty() || d_updating )
        return;

    SoundSettings::Strip v;
    v.gain = st.gain->value() / 100.0f;
    v.pan = st.pan->value() / 100.0f;
    v.send = st.send->value() / 100.0f;
    v.mute = st.mute->isChecked();
    d_set->strips[st.voice] = v;
    emit changed();
}

void Mixer::onGain(int v)
{
    const int slot = sender()->property("slot").toInt();
    if( Synth* y = synth(slot) )
        y->setChannelGain(slot & 0xf, v / 100.0f);
    store(slot);
}

void Mixer::onPan(int v)
{
    const int slot = sender()->property("slot").toInt();
    if( Synth* y = synth(slot) )
        y->setChannelPan(slot & 0xf, v / 100.0f);
    store(slot);
}

void Mixer::onSend(int v)
{
    const int slot = sender()->property("slot").toInt();
    if( Synth* y = synth(slot) )
        y->setChannelSend(slot & 0xf, v / 100.0f);
    store(slot);
}

void Mixer::onMute(bool on)
{
    const int slot = sender()->property("slot").toInt();
    if( Synth* y = synth(slot) )
        y->setChannelMute(slot & 0xf, on);
    store(slot);
}

void Mixer::setMaster(float g)
{
    if( int(g * 100) == d_master->value() )
        return;
    d_master->setValue(int(g * 100));
}

float Mixer::master() const
{
    return d_master->value() / 100.0f;
}

void Mixer::onMaster(int v)
{
    if( d_updating )
        return;

    SoundSettings global = SoundSettings::global();
    global.master = v / 100.0f;
    global.saveGlobal();
    if( d_synths )
        d_synths->setMasterGain(global.master);
    emit masterChanged(global.master);
}

void Mixer::onReverb(int)
{
    if( d_updating )
        return;

    d_set->room = d_room->value() / 100.0f;
    d_set->damp = d_damp->value() / 100.0f;
    d_set->wet = d_wet->value() / 100.0f;
    d_set->width = d_width->value() / 100.0f;
    d_set->applyReverbTo(d_synths);
    emit changed();
}

void Mixer::onShowAll(bool on)
{
    for( int slot = 0; slot < Slots; slot++ )
    {
        if( on )
        {
            build(slot);
            if( d_strips[slot].voice.isEmpty() )
            d_strips[slot].name->setText(d_synths && d_synths->synth(0) ?
                                         d_synths->synth(0)->presetName(slot) : QString());
        }
        d_strips[slot].setVisible(on || !d_strips[slot].voice.isEmpty());
    }
}

void Mixer::onTimer()
{
    sync();
    for( int slot = 0; slot < Slots; slot++ )
    {
        Strip& st = d_strips[slot];
        Synth* y = synth(slot);

        if( st.level && y )
        {
            const float l = y->channelLevel(slot & 0xf);
            const int db = l > 0.001f ? int(20.0f * log10f(l)) + 60 : 0;
            st.level->setValue(db < 0 ? 0 : db > 60 ? 60 : db);
        }
    }
}

void Mixer::refresh()
{
    const float masterGain = SoundSettings::global().master;
    d_updating = true;
    d_room->setValue(int(d_set->room * 100));
    d_damp->setValue(int(d_set->damp * 100));
    d_wet->setValue(int(d_set->wet * 100));
    d_width->setValue(int(d_set->width * 100));
    d_master->setValue(int(masterGain * 100));
    d_updating = false;
    d_set->applyReverbTo(d_synths);
    if( d_synths )
        d_synths->setMasterGain(masterGain);

    sync();

    for( int slot = 0; slot < Slots; slot++ )
    {
        Strip& st = d_strips[slot];
        if( st.name && !st.voice.isEmpty() )
            apply(slot);
    }
}

void Mixer::sync()
{
    for( int slot = 0; slot < Slots; slot++ )
    {
        Strip& st = d_strips[slot];

        const QString name = d_seq ? d_seq->voiceName(0, slot) : QString();
        if( !name.isEmpty() && name != st.voice )
        {
            build(slot);
            st.voice = name;
            st.name->setText(name);
            st.setVisible(true);
            apply(slot);
        }else if( name.isEmpty() && !st.voice.isEmpty() )
        {
            st.voice.clear();
            st.setVisible(d_showAll->isChecked() && slot < 16);
        }
    }
}

int Mixer::font(int slot) const
{
    if( d_seq == 0 )
        return 0;

    const QList<Sequencer::SoundRequest> requests = d_seq->soundRequests();
    for( int i = 0; i < requests.size(); i++ )
        if( requests[i].channel == slot )
            return requests[i].fontIndex;
    return 0;
}

Synth* Mixer::synth(int slot) const
{
    return d_synths ? d_synths->synth(font(slot)) : 0;
}
