#ifndef SHNREADER_H
#define SHNREADER_H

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

#include <QVariant>
#include <QSettings>
#include <QSet>
#include "KanLexer.h"

namespace Shn
{
    struct ShnItem
    {
        enum Kind { InvalidKind, StringKind, IdentKind, IntegerKind, RealKind, BooleanKind };
        Kind kind;
        QVariant value;
        Token token;
        ShnItem():kind(InvalidKind) {}
    };

    struct ShnVoice
    {
        QString name, font, sound;
        bool hasFont, hasSound, hasGain, hasPan, hasSend, hasMute, mute;
        double gain, pan, send;
        ShnVoice():hasFont(false),hasSound(false),hasGain(false),hasPan(false),hasSend(false),
            hasMute(false),mute(false),gain(1.0),pan(0.0),send(1.0) {}
    };

    class ShnReader
    {
    public:
        ShnReader(QIODevice& device, const QString& path, QSettings::SettingsMap& map):
            d_map(map),d_path(path),d_failed(false),d_moduleCount(0),d_fontCount(0),
            d_soundCount(0),d_stripCount(0)
        {
            d_map.clear();
            d_map.insert("Modules/size", 0);
            d_map.insert("Sound/Fonts/size", 0);
            d_map.insert("Sound/Sounds/size", 0);
            d_map.insert("Sound/Strips/size", 0);
            d_lexer.setStream(&device, path);
            d_lexer.setIgnoreComments(true);
            d_token = d_lexer.nextToken();
        }

        bool read()
        {
            while( !d_failed && !d_token.isEof() )
                readEntry();
            if( d_failed )
                return false;
            d_map.insert("Modules/size", d_moduleCount);
            d_map.insert("Sound/Fonts/size", d_fontCount);
            d_map.insert("Sound/Sounds/size", d_soundCount);
            d_map.insert("Sound/Strips/size", d_stripCount);
            return true;
        }

    private:
        enum TopKey
        {
            UnknownKey, MainKey, SeedKey, ModulesKey, ParamsKey, WatchKey,
            WorkingDirKey, BuildDirKey, MidiPortKey, MidiInKey, FontsKey,
            RoomKey, DampKey, WetKey, WidthKey, ExportGainKey, LookaheadKey
        };

        QSettings::SettingsMap& d_map;
        QString d_path;
        Lexer d_lexer;
        Token d_token;
        bool d_failed;
        QSet<QString> d_seenKeys;
        QSet<QString> d_seenVoices;
        int d_moduleCount, d_fontCount, d_soundCount, d_stripCount;

        void next()
        {
            d_token = d_lexer.nextToken();
        }

        bool fail(const Token& token, const QString& message)
        {
            if( !d_failed )
                qCritical("%s:%d:%d: %s", qPrintable(d_path), int(token.d_lineNr),
                          int(token.d_colNr), qPrintable(message));
            d_failed = true;
            return false;
        }

        TopKey topKey(const QString& key) const
        {
            if( key == "main" )
                return MainKey;
            if( key == "seed" )
                return SeedKey;
            if( key == "modules" )
                return ModulesKey;
            if( key == "params" )
                return ParamsKey;
            if( key == "watch" )
                return WatchKey;
            if( key == "workingdir" )
                return WorkingDirKey;
            if( key == "builddir" )
                return BuildDirKey;
            if( key == "midiport" )
                return MidiPortKey;
            if( key == "midiin" )
                return MidiInKey;
            if( key == "fonts" )
                return FontsKey;
            if( key == "room" )
                return RoomKey;
            if( key == "damp" )
                return DampKey;
            if( key == "wet" )
                return WetKey;
            if( key == "width" )
                return WidthKey;
            if( key == "exportgain" )
                return ExportGainKey;
            if( key == "lookahead" )
                return LookaheadKey;
            return UnknownKey;
        }

        bool isNumber(const ShnItem& item) const
        {
            return item.kind == ShnItem::IntegerKind || item.kind == ShnItem::RealKind;
        }

        bool checkRange(const ShnItem& item, const QString& key, const QString& range,
                        double minimum, double maximum)
        {
            const double value = item.value.toDouble();
            if( value < minimum || value > maximum )
                return fail(item.token, QString("%1 out of range %2").arg(key).arg(range));
            return true;
        }

        bool readItem(ShnItem& item)
        {
            item.token = d_token;
            if( d_token.d_type == Tok_Invalid )
                return fail(d_token, "invalid token");
            if( d_token.d_type == Tok_Minus )
            {
                const Token minus = d_token;
                next();
                if( d_token.d_type == Tok_integer )
                {
                    bool ok = false;
                    const int value = (QString("-") + QString::fromLatin1(d_token.d_val)).toInt(&ok);
                    if( !ok )
                        return fail(minus, "wrong value type");
                    item.kind = ShnItem::IntegerKind;
                    item.value = value;
                    next();
                    return true;
                }else if( d_token.d_type == Tok_real )
                {
                    bool ok = false;
                    const double value = (QString("-") + QString::fromLatin1(d_token.d_val)).toDouble(&ok);
                    if( !ok )
                        return fail(minus, "wrong value type");
                    item.kind = ShnItem::RealKind;
                    item.value = value;
                    next();
                    return true;
                }else
                    return fail(minus, "wrong value type");
            }else if( d_token.d_type == Tok_integer )
            {
                bool ok = false;
                const int value = QString::fromLatin1(d_token.d_val).toInt(&ok);
                if( !ok )
                    return fail(d_token, "wrong value type");
                item.kind = ShnItem::IntegerKind;
                item.value = value;
                next();
                return true;
            }else if( d_token.d_type == Tok_real )
            {
                bool ok = false;
                const double value = QString::fromLatin1(d_token.d_val).toDouble(&ok);
                if( !ok )
                    return fail(d_token, "wrong value type");
                item.kind = ShnItem::RealKind;
                item.value = value;
                next();
                return true;
            }else if( d_token.d_type == Tok_string )
            {
                item.kind = ShnItem::StringKind;
                item.value = QString::fromUtf8(d_token.d_val);
                next();
                return true;
            }else if( d_token.d_type == Tok_ident )
            {
                item.kind = ShnItem::IdentKind;
                item.value = QString::fromUtf8(d_token.d_val);
                next();
                return true;
            }else if( d_token.d_type == Tok_TRUE || d_token.d_type == Tok_FALSE )
            {
                item.kind = ShnItem::BooleanKind;
                item.value = d_token.d_type == Tok_TRUE;
                next();
                return true;
            }
            return fail(d_token, "wrong value type");
        }

        bool readList(QList<ShnItem>& items)
        {
            ShnItem item;
            if( !readItem(item) )
                return false;
            items.append(item);
            while( d_token.d_type == Tok_Comma )
            {
                const Token comma = d_token;
                next();
                if( d_token.isEof() )
                    return fail(comma, "wrong value type");
                if( !readItem(item) )
                    return false;
                items.append(item);
            }
            return true;
        }

        bool readEntry()
        {
            if( d_token.d_type == Tok_Invalid )
                return fail(d_token, "invalid token");
            if( d_token.d_type != Tok_ident )
                return fail(d_token, "invalid token");

            const Token keyToken = d_token;
            const QString keyText = QString::fromUtf8(d_token.d_val);
            const QString key = keyText.toLower();
            next();
            if( key == "voice" )
                return readVoice();

            const TopKey kind = topKey(key);
            if( kind == UnknownKey )
                return fail(keyToken, QString("unknown key '%1'").arg(keyText));
            if( d_seenKeys.contains(key) )
                return fail(keyToken, QString("duplicate key '%1'").arg(keyText));
            d_seenKeys.insert(key);
            if( d_token.d_type == Tok_Invalid )
                return fail(d_token, "invalid token");
            if( d_token.d_type != Tok_Colon && d_token.d_type != Tok_ColonEq )
                return fail(d_token, "missing ':' or ':='");
            next();

            QList<ShnItem> items;
            if( !readList(items) )
                return false;
            return setTopValue(kind, keyText, items);
        }

        bool setTopValue(TopKey kind, const QString& keyText, const QList<ShnItem>& items)
        {
            const bool listKey = kind == ModulesKey || kind == ParamsKey ||
                kind == WatchKey || kind == FontsKey;
            if( !listKey && items.size() > 1 )
                return fail(items[1].token, "list given to scalar key");

            if( kind == ModulesKey || kind == ParamsKey || kind == WatchKey || kind == FontsKey )
            {
                QStringList strings;
                for( int i = 0; i < items.size(); i++ )
                {
                    if( items[i].kind != ShnItem::StringKind )
                        return fail(items[i].token, "wrong value type");
                    strings.append(items[i].value.toString());
                }
                if( kind == ModulesKey )
                {
                    d_moduleCount = strings.size();
                    for( int i = 0; i < strings.size(); i++ )
                        d_map.insert(QString("Modules/%1/RelPath").arg(i + 1), strings[i]);
                }else if( kind == ParamsKey )
                    d_map.insert("Params", strings);
                else if( kind == WatchKey )
                    d_map.insert("TraceWatch", strings);
                else
                {
                    d_fontCount = strings.size();
                    for( int i = 0; i < strings.size(); i++ )
                        d_map.insert(QString("Sound/Fonts/%1/Path").arg(i + 1), strings[i]);
                }
                return true;
            }

            const ShnItem& item = items.first();
            if( kind == MainKey )
            {
                if( item.kind == ShnItem::StringKind )
                    d_map.insert("MainModule", item.value);
                else if( item.kind == ShnItem::IdentKind )
                    d_map.insert("MainModule", item.value.toString().toUtf8());
                else
                    return fail(item.token, "wrong value type");
            }else if( kind == SeedKey || kind == MidiPortKey || kind == MidiInKey || kind == LookaheadKey )
            {
                if( item.kind != ShnItem::IntegerKind )
                    return fail(item.token, "wrong value type");
                if( kind == SeedKey )
                {
                    if( !checkRange(item, keyText, "1..2147483645", 1.0, 2147483645.0) )
                        return false;
                    d_map.insert("Seed", item.value);
                }else if( kind == MidiPortKey )
                {
                    if( !checkRange(item, keyText, "-2..2147483647", -2.0, 2147483647.0) )
                        return false;
                    d_map.insert("MidiPort", item.value);
                }else if( kind == MidiInKey )
                {
                    if( !checkRange(item, keyText, "-2..2147483647", -2.0, 2147483647.0) )
                        return false;
                    d_map.insert("MidiIn", item.value);
                }else
                {
                    if( !checkRange(item, keyText, "10..2000", 10.0, 2000.0) )
                        return false;
                    d_map.insert("Sound/Lookahead", item.value);
                }
            }else if( kind == WorkingDirKey || kind == BuildDirKey )
            {
                if( item.kind != ShnItem::StringKind )
                    return fail(item.token, "wrong value type");
                d_map.insert(kind == WorkingDirKey ? "WorkingDir" : "BuildDir", item.value);
            }else
            {
                if( !isNumber(item) )
                    return fail(item.token, "wrong value type");
                if( kind == RoomKey || kind == DampKey || kind == WetKey || kind == WidthKey )
                {
                    if( !checkRange(item, keyText, "0..1", 0.0, 1.0) )
                        return false;
                }else if( kind == ExportGainKey )
                {
                    if( !checkRange(item, keyText, "-24..12", -24.0, 12.0) )
                        return false;
                }
                QString mapKey;
                if( kind == RoomKey )
                    mapKey = "Sound/Room";
                else if( kind == DampKey )
                    mapKey = "Sound/Damp";
                else if( kind == WetKey )
                    mapKey = "Sound/Wet";
                else if( kind == WidthKey )
                    mapKey = "Sound/Width";
                else if( kind == ExportGainKey )
                    mapKey = "Sound/ExportGainDb";
                d_map.insert(mapKey, item.value);
            }
            return true;
        }

        bool readVoice()
        {
            if( d_token.d_type == Tok_Invalid )
                return fail(d_token, "invalid token");
            if( d_token.d_type != Tok_string )
                return fail(d_token, "wrong value type");
            const Token nameToken = d_token;
            ShnVoice voice;
            voice.name = QString::fromUtf8(d_token.d_val);
            const QString foldedName = voice.name.toLower();
            if( d_seenVoices.contains(foldedName) )
                return fail(nameToken, "duplicate voice name");
            d_seenVoices.insert(foldedName);
            next();

            QSet<QString> seen;
            while( d_token.d_type != Tok_END )
            {
                if( d_token.isEof() )
                    return fail(d_token, "missing END");
                if( d_token.d_type == Tok_Invalid )
                    return fail(d_token, "invalid token");
                if( d_token.d_type != Tok_ident )
                    return fail(d_token, "invalid token");

                const Token fieldToken = d_token;
                const QString fieldText = QString::fromUtf8(d_token.d_val);
                const QString field = fieldText.toLower();
                if( seen.contains(field) )
                    return fail(fieldToken, QString("duplicate key '%1'").arg(fieldText));
                if( field != "font" && field != "sound" && field != "gain" &&
                    field != "pan" && field != "send" && field != "mute" )
                    return fail(fieldToken, QString("unknown key '%1'").arg(fieldText));
                seen.insert(field);
                next();
                if( d_token.d_type == Tok_Invalid )
                    return fail(d_token, "invalid token");
                if( d_token.d_type != Tok_Colon && d_token.d_type != Tok_ColonEq )
                    return fail(d_token, "missing ':' or ':='");
                next();

                ShnItem item;
                if( !readItem(item) )
                    return false;
                if( d_token.d_type == Tok_Comma )
                    return fail(d_token, "list given to scalar key");
                if( field == "font" || field == "sound" )
                {
                    if( item.kind != ShnItem::StringKind )
                        return fail(item.token, "wrong value type");
                    if( field == "font" )
                    {
                        voice.font = item.value.toString();
                        voice.hasFont = true;
                    }else
                    {
                        voice.sound = item.value.toString();
                        voice.hasSound = true;
                    }
                }else if( field == "mute" )
                {
                    if( item.kind != ShnItem::BooleanKind )
                        return fail(item.token, "wrong value type");
                    voice.mute = item.value.toBool();
                    voice.hasMute = true;
                }else
                {
                    if( !isNumber(item) )
                        return fail(item.token, "wrong value type");
                    if( field == "gain" )
                    {
                        if( !checkRange(item, fieldText, "0..2", 0.0, 2.0) )
                            return false;
                        voice.gain = item.value.toDouble();
                        voice.hasGain = true;
                    }else if( field == "pan" )
                    {
                        if( !checkRange(item, fieldText, "-1..1", -1.0, 1.0) )
                            return false;
                        voice.pan = item.value.toDouble();
                        voice.hasPan = true;
                    }else
                    {
                        if( !checkRange(item, fieldText, "0..2", 0.0, 2.0) )
                            return false;
                        voice.send = item.value.toDouble();
                        voice.hasSend = true;
                    }
                }
            }
            next();

            if( voice.hasFont && !voice.hasSound )
                return fail(nameToken, "font requires sound");
            if( voice.hasSound && !voice.hasFont )
                return fail(nameToken, "sound requires font");
            if( voice.hasFont )
            {
                const QString prefix = QString("Sound/Sounds/%1/").arg(++d_soundCount);
                d_map.insert(prefix + "Voice", voice.name);
                d_map.insert(prefix + "Font", voice.font);
                d_map.insert(prefix + "Sound", voice.sound);
            }
            if( voice.hasGain || voice.hasPan || voice.hasSend || voice.hasMute )
            {
                const QString prefix = QString("Sound/Strips/%1/").arg(++d_stripCount);
                d_map.insert(prefix + "Voice", voice.name);
                d_map.insert(prefix + "Gain", voice.gain);
                d_map.insert(prefix + "Pan", voice.pan);
                d_map.insert(prefix + "Send", voice.send);
                d_map.insert(prefix + "Mute", voice.mute);
            }
            return true;
        }
    };
}

#endif SHNREADER_H
