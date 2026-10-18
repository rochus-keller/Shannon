/*
* Copyright 2026 Rochus Keller <mailto:me@rochus-keller.ch>
*
*  This file is part of the Kanon algorithmic composition language project.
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

#include "ShnSequencer.h"
#include "ShnEvent.h"
#include "ShnSound.h"
#include <LjTools/Engine3.h>
#include <lua.hpp>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QElapsedTimer>
#include <QtDebug>
using namespace Shn;

QString Sequencer::s_runtimeDir;
static Sequencer* s_inst = 0;

extern "C" void shn_voice(int font, int chan, const char* name, const char* requested,
                           const char* sound, const char* how)
{
    if( s_inst )
        s_inst->setVoiceName(font, chan, name, requested, sound, how);
}

extern "C" int shn_resolve(const char* voice, const char* requested, int gm, int* bank,
                            int* program, char* how, int howSize, char* sound, int soundSize)
{
    if( s_inst == 0 )
        return 0;
    return s_inst->resolveSound(voice ? voice : "", requested ? requested : "", gm,
                                bank, program, how, howSize, sound, soundSize);
}

QString Sequencer::voiceName(int port, int chan) const
{
    QMutex& m = const_cast<QMutex&>(d_lock);
    m.lock();
    Q_UNUSED(port);
    const QByteArray n = d_voiceNames.value(chan);
    m.unlock();
    return QString::fromUtf8(n);
}

void Sequencer::setVoiceName(int font, int chan, const QByteArray& name, const QByteArray& requested,
                             const QByteArray& sound, const QByteArray& how)
{
    SoundRequest request;
    request.voice = QString::fromUtf8(name);
    request.requested = QString::fromUtf8(requested);
    const SoundFontInfo* fi = d_soundIndex ? d_soundIndex->font(font) : 0;
    request.font = fi ? fi->name : QString::number(font);
    request.sound = QString::fromUtf8(sound);
    request.how = QString::fromUtf8(how);
    request.fontIndex = font;
    request.channel = chan;
    d_lock.lock();
    d_voiceNames[chan] = name;
    d_soundRequests.append(request);
    d_lock.unlock();
}

QList<Sequencer::SoundRequest> Sequencer::soundRequests() const
{
    QMutex& m = const_cast<QMutex&>(d_lock);
    m.lock();
    const QList<SoundRequest> requests = d_soundRequests;
    m.unlock();
    return requests;
}

int Sequencer::resolveSound(const QByteArray& voice, const QByteArray& requested, int gm,
                            int* bank, int* program, char* how, int howSize,
                            char* sound, int soundSize)
{
    const QString voiceName = QString::fromUtf8(voice);
    const QString instrument = QString::fromUtf8(requested).trimmed();
    int font = 0;
    int preset = -1;
    QString method = "default";
    QString actual = instrument;
    const SoundIndex* index = d_soundIndex;
    const SoundFontInfo* fi = 0;
    const SoundPreset* sp = 0;
    bool tableChoice = false;
    if( d_soundSettings )
    {
        QMap<QString,SoundSettings::SoundChoice>::const_iterator ci = d_soundSettings->sounds.constFind(voiceName);
        if( ci != d_soundSettings->sounds.constEnd() )
        {
            tableChoice = true;
            const QString selectedFont = ci.value().font;
            if( selectedFont.compare("Default", Qt::CaseInsensitive) == 0 ||
                selectedFont.compare("Embedded default", Qt::CaseInsensitive) == 0 )
                font = 0;
            else if( selectedFont.compare("General MIDI", Qt::CaseInsensitive) == 0 && index )
                font = index->generalMidiFont();
            else if( index )
                font = index->findFont(selectedFont);
            preset = font >= 0 && index ? index->findPreset(font, ci.value().sound) : -1;
            if( preset >= 0 )
            {
                fi = index->font(font);
                sp = fi ? &fi->presets[preset] : 0;
                method = "Sounds table";
                actual = sp ? sp->name : ci.value().sound;
            }else
            {
                if( !d_warnedVoices.contains(voiceName) )
                {
                    qWarning("sound %s not found for voice %s; using default",
                             qPrintable(ci.value().sound), qPrintable(voiceName));
                    d_warnedVoices.append(voiceName);
                }
                tableChoice = false;
                font = 0;
            }
        }
    }
    if( !tableChoice && index )
    {
        for( int i = 1; i < index->count(); i++ )
        {
            preset = index->findPreset(i, instrument);
            if( preset >= 0 )
            {
                font = i;
                fi = index->font(i);
                sp = fi ? &fi->presets[preset] : 0;
                method = "font preset";
                actual = sp ? sp->name : instrument;
                break;
            }
        }
        if( sp == 0 )
        {
            preset = index->findPreset(0, instrument);
            if( preset >= 0 )
            {
                font = 0;
                fi = index->font(0);
                sp = fi ? &fi->presets[preset] : 0;
                method = "default preset";
                actual = sp ? sp->name : instrument;
            }
        }
        if( sp == 0 && gm >= 0 )
        {
            *bank = 0;
            *program = gm;
            font = index->generalMidiFont();
            if( font >= 0 )
            {
                fi = index->font(font);
                method = "GM";
                actual = instrument;
            }else
            {
                if( d_synthActive && !d_warnedVoices.contains(voiceName) )
                {
                    qWarning("General MIDI soundfont not found for voice %s; using default",
                             qPrintable(voiceName));
                    d_warnedVoices.append(voiceName);
                }
                font = 0;
                method = "GM default fallback";
                actual = "Default";
            }
        }else if( sp == 0 && gm < 0 )
        {
            static const char* kits[] = { "Standard Kit", "Room Kit", "Power Kit", "Electronic Kit",
                "TR-808 Kit", "Jazz Kit", "Brush Kit", "Orchestra Kit", "SFX Kit", "Drums" };
            static const int kitPrograms[] = { 0, 8, 16, 24, 25, 32, 40, 48, 56, 0 };
            int kit = -1;
            for( int i = 0; i < 10; i++ )
                if( instrument.compare(QLatin1String(kits[i]), Qt::CaseInsensitive) == 0 )
                    kit = i;
            if( kit >= 0 )
            {
                *bank = 128;
                *program = kitPrograms[kit];
                font = index->generalMidiFont();
                if( font >= 0 )
                {
                    method = "GM kit";
                    actual = instrument;
                }else
                {
                    if( d_synthActive && !d_warnedVoices.contains(voiceName) )
                    {
                        qWarning("General MIDI drum soundfont not found for voice %s; using default",
                                 qPrintable(voiceName));
                        d_warnedVoices.append(voiceName);
                    }
                    font = 0;
                    method = "GM kit default fallback";
                    actual = "Default";
                }
            }else
            {
                if( !d_warnedVoices.contains(voiceName) )
                {
                    qWarning("sound %s not found for voice %s; using default",
                             qPrintable(instrument), qPrintable(voiceName));
                    d_warnedVoices.append(voiceName);
                }
                font = 0;
                method = "default fallback";
                actual = "Default";
            }
        }
    }
    if( sp )
    {
        *bank = sp->bank;
        *program = sp->program;
    }else if( method == "default fallback" )
    {
        *bank = 0;
        *program = 0;
    }
    if( howSize > 0 )
        qstrncpy(how, method.toUtf8().constData(), howSize);
    if( soundSize > 0 )
        qstrncpy(sound, actual.toUtf8().constData(), soundSize);
    return font < 0 ? 0 : font;
}

extern "C" int shn_rate()
{
    if( s_inst == 0 || s_inst->isMuted() )
        return -1;
    return s_inst->askRate();
}

extern "C" void shn_emit(int type, int tick, int chan, int d1, int d2, int val)
{
    Sequencer::emitEvent(type, tick, chan, d1, d2, val);
}

Sequencer::Sequencer():d_lua(0),d_lastTick(0),d_usPerQuarter(500000),d_finished(true),d_muted(false),
    d_synthActive(false),d_trace(false),d_rate(0),d_rateData(0),d_soundIndex(0),d_soundSettings(0)
{
}

Sequencer::~Sequencer()
{
    if( s_inst == this )
        s_inst = 0;
    delete d_lua;
}

void Sequencer::emitEvent(int type, int tick, int chan, int d1, int d2, int val)
{
    if( s_inst == 0 )
        return;
    s_inst->put(Event(type, tick < 0 ? 0 : tick, chan, d1, d2, val));
}

void Sequencer::put(const Event& ev)
{
    Event e = ev;
    if( e.tick < d_lastTick )
        e.tick = d_lastTick;
    d_lastTick = e.tick;
    if( e.type == Event::Tempo && e.val > 0 && e.val != d_usPerQuarter )
    {
        d_usPerQuarter = e.val;
        d_lock.lock();
        d_tempi.append(qMakePair(e.tick, e.val));
        d_lock.unlock();
    }
    for( int i = 0; i < d_sinks.size(); i++ )
        d_sinks[i]->put(e);
}

bool Sequencer::loadRuntime(QByteArray& code)
{
    QFile f( s_runtimeDir.isEmpty() ? QString(":/runtime/Shannon.lua") :
                                      QDir(s_runtimeDir).absoluteFilePath("Shannon.lua") );
    if( !f.open(QIODevice::ReadOnly) )
    {
        d_err = QString("cannot open runtime %1").arg(f.fileName());
        return false;
    }
    code = f.readAll();
    return true;
}

bool Sequencer::load(const QString& pieceFile, quint32 seed, const QMap<QByteArray,QByteArray>& params)
{
    return init(seed, params) && begin(pieceFile);
}

bool Sequencer::init(quint32 seed, const QMap<QByteArray,QByteArray>& params)
{
    d_err.clear();
    d_finished = true;
    d_lastTick = 0;
    d_usPerQuarter = 500000;
    d_muted = d_trace;
    d_lock.lock();
    d_tempi.clear();
    d_lock.unlock();
    delete d_lua;
    d_lua = new Lua::Engine3();
    d_lua->addStdLibs();
    d_lua->addLibrary(Lua::Engine3::PACKAGE);
    d_lua->addLibrary(Lua::Engine3::IO);
    d_lua->addLibrary(Lua::Engine3::OS);
    d_lua->addLibrary(Lua::Engine3::BIT);
    d_lua->addLibrary(Lua::Engine3::JIT);
    d_lua->addLibrary(Lua::Engine3::FFI);
    d_lua->addLibrary(Lua::Engine3::DBG);
    d_lua->setPrintToStdout(true);
    s_inst = this;

    lua_State* L = d_lua->getCtx();
    lua_pushlightuserdata(L, (void*)shn_emit);
    lua_setglobal(L, "SHN_EMIT");
    lua_pushlightuserdata(L, (void*)shn_rate);
    lua_setglobal(L, "SHN_RATE");
    lua_pushlightuserdata(L, (void*)shn_voice);
    lua_setglobal(L, "SHN_VOICE");
    lua_pushlightuserdata(L, (void*)shn_resolve);
    lua_setglobal(L, "SHN_RESOLVE");
    d_lock.lock();
    d_voiceNames.clear();
    d_soundRequests.clear();
    d_lock.unlock();
    d_warnedVoices.clear();
    lua_pushnumber(L, seed);
    lua_setglobal(L, "SHN_SEED");
    lua_newtable(L);
    QMap<QByteArray,QByteArray>::const_iterator i;
    for( i = params.begin(); i != params.end(); ++i )
    {
        lua_pushstring(L, i.value().constData());
        lua_setfield(L, -2, i.key().constData());
    }
    lua_setglobal(L, "SHN_PARAMS");
    lua_pushboolean(L, d_trace);
    lua_setglobal(L, "SHN_TRACE");
    lua_newtable(L);
    for( int j = 0; j < d_traceWatch.size(); j++ )
    {
        lua_pushstring(L, d_traceWatch[j].toUtf8().constData());
        lua_rawseti(L, -2, j + 1);
    }
    lua_setglobal(L, "SHN_TRACEWATCH");

    QByteArray rt;
    if( !loadRuntime(rt) )
        return false;
    if( !d_lua->addPreloadLib(rt, "Shannon") )
    {
        d_err = QString::fromUtf8(d_lua->getLastError());
        return false;
    }
    return true;
}

bool Sequencer::begin(const QString& pieceFile)
{
    d_err.clear();
    const QFileInfo info(pieceFile);
    QByteArray cmd;
    if( info.suffix() == "luabc" )
    {
        // generated Kanon modules: preload all modules of the directory, then start the main module
        const QFileInfoList mods = info.absoluteDir().entryInfoList(QStringList() << "*.luabc", QDir::Files);
        foreach( const QFileInfo& m, mods )
        {
            QFile f(m.absoluteFilePath());
            if( !f.open(QIODevice::ReadOnly) || !d_lua->addPreloadLib(f.readAll(), m.completeBaseName().toUtf8()) )
            {
                d_err = QString("cannot load %1").arg(m.filePath());
                return false;
            }
        }
        cmd = "require('Shannon').main('" + info.completeBaseName().toUtf8() + "')";
    }else
    {
        QFile f(pieceFile);
        if( !f.open(QIODevice::ReadOnly) )
        {
            d_err = QString("cannot open %1").arg(pieceFile);
            return false;
        }
        cmd = f.readAll();
    }
    if( !d_lua->executeCmd(cmd, "@" + info.fileName().toUtf8()) )
    {
        d_err = QString::fromUtf8(d_lua->getLastError());
        return false;
    }
    d_finished = false;
    return true;
}

bool Sequencer::advance(quint32 untilTick)
{
    // generates all events with tick < untilTick
    if( d_finished || d_lua == 0 )
        return false;
    lua_State* L = d_lua->getCtx();
    const int top = lua_gettop(L);
    lua_getglobal(L, "require");
    lua_pushstring(L, "Shannon");
    if( !d_lua->pcall(1, 1) )
    {
        d_err = QString::fromUtf8(d_lua->getLastError());
        lua_settop(L, top);
        d_finished = true;
        return false;
    }
    lua_getfield(L, -1, "run_until");
    lua_pushnumber(L, untilTick);
    if( !d_lua->pcall(1, 1) )
    {
        d_err = QString::fromUtf8(d_lua->getLastError());
        lua_settop(L, top);
        d_finished = true;
        put(Event(Event::End, d_lastTick, 0, 0, 0));
        return false;
    }
    const bool alive = lua_toboolean(L, -1);
    lua_settop(L, top);
    if( !alive )
    {
        d_finished = true;
        put(Event(Event::End, d_lastTick, 0, 0, 0));
    }
    return true;
}

bool Sequencer::skipTo(double ms)
{
    class ChaseSink : public EventSink
    {
    public:
        QMap<int,Event> d_state;
        bool d_ended;
        ChaseSink():d_ended(false) {}
        void put(const Event& e)
        {
            const int ch = e.chan * 256;
            switch( e.type )
            {
            case Event::Control:
                if( e.d1 == 0 )
                    d_state[ch] = e;
                else if( e.d1 == 32 )
                    d_state[ch + 1] = e;
                else if( e.d1 < 120 )
                    d_state[ch + 3 + e.d1] = e;
                break;
            case Event::Program:
                d_state[ch + 2] = e;
                break;
            case Event::PitchBend:
                d_state[ch + 255] = e;
                break;
            case Event::Tempo:
                d_state[-1] = e;
                break;
            case Event::End:
                d_ended = true;
                break;
            }
        }
    };

    if( ms <= 0 || d_finished || d_lua == 0 )
        return true;
    ChaseSink chase;
    const QList<EventSink*> sinks = d_sinks;
    d_sinks.clear();
    d_sinks.append(&chase);
    d_muted = true;
    bool ok = true;
    quint32 pos = d_lastTick;
    while( ok && !d_finished )
    {
        const quint32 target = tickAt(ms);
        if( pos >= target )
            break;
        pos = qMin(target, pos + quint32(ppq()));
        ok = advance(pos);
        if( ok && usesInput() )
        {
            d_err = "the piece uses live input (MIDIIN, RATE) and cannot be positioned";
            ok = false;
        }
    }
    d_muted = false;
    d_sinks = sinks;
    if( !ok )
        return false;
    if( pos > d_lastTick )
        d_lastTick = pos;
    QMap<int,Event>::const_iterator i;
    for( i = chase.d_state.begin(); i != chase.d_state.end(); ++i )
    {
        Event e = i.value();
        e.tick = d_lastTick;
        for( int j = 0; j < d_sinks.size(); j++ )
            d_sinks[j]->put(e);
    }
    if( chase.d_ended )
        put(Event(Event::End, d_lastTick, 0, 0, 0));
    return true;
}

bool Sequencer::measure(double maxMs, int cpuMs, Extent& x)
{
    x = Extent();
    if( d_lua == 0 )
        return false;
    const QList<EventSink*> sinks = d_sinks;
    d_sinks.clear();
    d_muted = true;
    QElapsedTimer timer;
    timer.start();
    bool ok = true;
    quint32 t = d_lastTick;
    while( !d_finished )
    {
        t += ppq() * 64;
        if( !advance(t) )
        {
            ok = false;
            break;
        }
        if( msAt(t) >= maxMs || timer.elapsed() > cpuMs )
            break;
    }
    x.bounded = ok && d_finished;
    x.ticks = x.bounded ? d_lastTick : tickAt(maxMs);
    x.ms = x.bounded ? msAt(x.ticks) : maxMs;
    x.interactive = usesInput();
    d_muted = false;
    d_sinks = sinks;
    d_finished = true;
    return ok;
}

bool Sequencer::usesInput()
{
    if( d_lua == 0 )
        return false;
    lua_State* L = d_lua->getCtx();
    const int top = lua_gettop(L);
    lua_getglobal(L, "package");
    lua_getfield(L, -1, "loaded");
    lua_getfield(L, -1, "Shannon");
    bool res = false;
    if( lua_istable(L, -1) )
    {
        lua_getfield(L, -1, "uses_input");
        res = lua_toboolean(L, -1);
    }
    lua_settop(L, top);
    return res;
}

double Sequencer::msAt(quint32 tick) const
{
    QMutex& m = const_cast<QMutex&>(d_lock);
    m.lock();
    double ms = 0;
    quint32 t0 = 0, us = 500000;
    for( int i = 0; i < d_tempi.size() && d_tempi[i].first < tick; i++ )
    {
        ms += double(d_tempi[i].first - t0) * us / ( 1000.0 * ppq() );
        t0 = d_tempi[i].first;
        us = d_tempi[i].second;
    }
    m.unlock();
    return ms + double(tick - t0) * us / ( 1000.0 * ppq() );
}

quint32 Sequencer::tickAt(double ms) const
{
    QMutex& m = const_cast<QMutex&>(d_lock);
    m.lock();
    double ms0 = 0;
    quint32 t0 = 0, us = 500000;
    for( int i = 0; i < d_tempi.size(); i++ )
    {
        const double next = ms0 + double(d_tempi[i].first - t0) * us / ( 1000.0 * ppq() );
        if( next > ms )
            break;
        ms0 = next;
        t0 = d_tempi[i].first;
        us = d_tempi[i].second;
    }
    m.unlock();
    const double t = double(t0) + ( ms - ms0 ) * 1000.0 * ppq() / us;
    return t >= 4294967295.0 ? 4294967295u : quint32(t + 0.5);
}

Player::Player(Sequencer* s, Clock* c, int lookaheadMs, QObject* parent):QThread(parent),
    d_seq(s),d_clock(c),d_lookahead(lookaheadMs),d_stop(false)
{
}

void Player::stop()
{
    d_stop = true;
    wait();
}

void Player::run()
{
    d_stop = false;
    while( !d_stop && !d_seq->isFinished() )
    {
        const double ticksPerMs = double(d_seq->ppq()) * 1000.0 / double(d_seq->usPerQuarter());
        const quint32 target = d_clock->currentTick() + quint32(d_lookahead * ticksPerMs);
        if( !d_seq->advance(target) )
        {
            d_err = d_seq->lastError();
            break;
        }
        QThread::msleep(5);
    }
}
