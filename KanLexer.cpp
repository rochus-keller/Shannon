/*
*  Copyright (C) 2025 Rochus Keller (me@rochus-keller.ch)
*
*  This file is part of the Kanon algorithmic composition language project.
*
*
*  GNU Lesser General Public License Usage
*  This file may be used under the terms of the GNU Lesser
*  General Public License version 2.1 or version 3 as published by the Free
*  Software Foundation and appearing in the file LICENSE.LGPLv21 and
*  LICENSE.LGPLv3 included in the packaging of this file. Please review the
*  following information to ensure the GNU Lesser General Public License
*  requirements will be met: https://www.gnu.org/licenses/lgpl.html and
*  http://www.gnu.org/licenses/old-licenses/lgpl-2.1.html.
*/

#include "KanLexer.h"
#include <QBuffer>
#include <QFile>
#include <ctype.h>
using namespace Kan;

Lexer::Lexer(QObject *parent) : QObject(parent),
    d_in(0),d_lineNr(0),d_colNr(0),d_sloc(0),d_ignoreComments(true),d_lineCounted(false)
{
}

void Lexer::setStream(QIODevice* in, const QString& sourcePath)
{
    if( in == 0 )
        setStream( sourcePath );
    else
    {
        d_in = in;
        d_lineNr = 0;
        d_colNr = 0;
        d_line.clear();
        d_buffer.clear();
        d_sloc = 0;
        d_sourcePath = sourcePath;
    }
}

bool Lexer::setStream(const QString& sourcePath)
{
    QFile* file = new QFile(sourcePath, this);
    if( !file->open(QIODevice::ReadOnly) )
    {
        delete file;
        return false;
    }
    setStream( file, sourcePath );
    return true;
}

Token Lexer::nextToken()
{
    Token t;
    if( !d_buffer.isEmpty() )
    {
        t = d_buffer.first();
        d_buffer.pop_front();
    }else
        t = nextTokenImp();
    while( t.d_type == Tok_Comment && d_ignoreComments )
        t = nextToken();
    return t;
}

Token Lexer::peekToken(quint8 lookAhead)
{
    Q_ASSERT( lookAhead > 0 );
    while( d_buffer.size() < lookAhead )
    {
        Token t = nextTokenImp();
        while( t.d_type == Tok_Comment && d_ignoreComments )
            t = nextTokenImp();
        d_buffer.push_back( t );
    }
    return d_buffer[ lookAhead - 1 ];
}

QList<Token> Lexer::tokens(const QByteArray& code, const QString& path)
{
    QBuffer in;
    in.setData( code );
    in.open(QIODevice::ReadOnly);
    setStream( &in, path );

    QList<Token> res;
    Token t = nextToken();
    while( t.isValid() )
    {
        res << t;
        t = nextToken();
    }
    d_in = 0;
    return res;
}

bool Lexer::isAscii(const QByteArray& str)
{
    for( int i = 0; i < str.size(); i++ )
    {
        if( quint8(str[i]) > 127 )
            return false;
    }
    return true;
}

Token Lexer::nextTokenImp()
{
    if( d_in == 0 )
        return token(Tok_Eof, 0);
    skipWhiteSpace();

    while( d_colNr >= d_line.size() )
    {
        if( d_in->atEnd() )
        {
            Token t = token( Tok_Eof, 0 );
            if( d_in->parent() == this )
                d_in->deleteLater();
            d_in = 0;
            return t;
        }
        nextLine();
        skipWhiteSpace();
    }
    Q_ASSERT( d_colNr < d_line.size() );
    const char ch = d_line[d_colNr];

    if( ch == '"' )
        return string();
    else if( ch == '{' )
        return phrase();
    else if( ::isalpha(ch) )
        return ident();
    else if( ::isdigit(ch) )
        return number();
    // else
    int pos = d_colNr;
    const TokenType tt = tokenTypeFromString(d_line,&pos);

    if( tt == Tok_Latt )
        return comment();
    else if( tt == Tok_2Slash )
    {
        const int len = d_line.size() - d_colNr;
        return token( Tok_Comment, len, d_line.mid(d_colNr,len) );
    }else if( tt == Tok_Invalid || pos == d_colNr )
        return token( Tok_Invalid, 1, QString("unexpected character '%1' %2").arg(ch).arg(int(quint8(ch))).toUtf8() );
    else
    {
        const int len = pos - d_colNr;
        return token( tt, len, d_line.mid(d_colNr,len) );
    }
}

int Lexer::skipWhiteSpace()
{
    const int colNr = d_colNr;
    while( d_colNr < d_line.size() && ::isspace( d_line[d_colNr] ) )
        d_colNr++;
    return d_colNr - colNr;
}

void Lexer::nextLine()
{
    d_colNr = 0;
    d_lineNr++;
    d_line = d_in->readLine();
    d_lineCounted = false;

    if( d_line.endsWith("\r\n") )
        d_line.chop(2);
    else if( d_line.endsWith('\n') || d_line.endsWith('\r') )
        d_line.chop(1);
}

int Lexer::lookAhead(int off) const
{
    if( int( d_colNr + off ) < d_line.size() )
        return d_line[ d_colNr + off ];
    else
        return 0;
}

Token Lexer::token(TokenType tt, int len, const QByteArray& val)
{
    if( tt != Tok_Invalid && tt != Tok_Comment && tt != Tok_Eof )
        countLine();

    QByteArray v = val;
    if( tt != Tok_Comment && tt != Tok_Invalid )
        v = Token::getSymbol(v);
    Token t( tt, d_lineNr, d_colNr + 1, len, v );
    d_colNr += len;
    t.d_sourcePath = d_sourcePath;
    return t;
}

Token Lexer::ident()
{
    // keywords are case-insensitive as in Pascal, declared identifiers are case-sensitive
    int off = 1;
    while( true )
    {
        const char c = lookAhead(off);
        if( !::isalnum(c) && c != '_' )
            break;
        else
            off++;
    }
    const QByteArray str = d_line.mid(d_colNr, off );
    Q_ASSERT( !str.isEmpty() );
    const QByteArray keyword = str.toUpper();
    int pos = 0;
    TokenType t = tokenTypeFromString( keyword, &pos );
    if( t != Tok_Invalid && ( pos != keyword.size() || !tokenTypeIsKeyword(t) ) )
        t = Tok_Invalid;
    if( t != Tok_Invalid )
        return token( t, off );
    else
        return token( Tok_ident, off, str );
}

Token Lexer::number()
{
    // integer  ::= digit {digit}
    // real     ::= digit {digit} '.' {digit} [('E' | 'e') ['+' | '-'] digit {digit}]
    // duration ::= digit {digit} ('n' | 'N') {'.'}
    // a letter, digit or '_' directly after a number is an error
    int off = 1;
    while( ::isdigit(lookAhead(off)) )
        off++;
    TokenType tt = Tok_integer;
    if( lookAhead(off) == 'n' || lookAhead(off) == 'N' )
    {
        off++;
        while( lookAhead(off) == '.' )
            off++;
        tt = Tok_duration;
    }else if( lookAhead(off) == '.' )
    {
        off++;
        while( ::isdigit(lookAhead(off)) )
            off++;
        if( lookAhead(off) == 'E' || lookAhead(off) == 'e' )
        {
            int exp = off + 1;
            if( lookAhead(exp) == '+' || lookAhead(exp) == '-' )
                exp++;
            if( !::isdigit(lookAhead(exp)) )
            {
                while( ::isalnum(lookAhead(exp)) || lookAhead(exp) == '_' )
                    exp++;
                return token( Tok_Invalid, exp, "invalid exponent" );
            }
            while( ::isdigit(lookAhead(exp)) )
                exp++;
            off = exp;
        }
        tt = Tok_real;
    }
    const char c = lookAhead(off);
    if( ::isalnum(c) || c == '_' )
    {
        while( ::isalnum(lookAhead(off)) || lookAhead(off) == '_' )
            off++;
        return token( Tok_Invalid, off, tt == Tok_duration ? "invalid duration literal" : "invalid number literal" );
    }
    return token( tt, off, d_line.mid(d_colNr, off) );
}

Token Lexer::comment()
{
    // (* ... *) nest and may span lines
    const int startLine = d_lineNr;
    const int startCol = d_colNr;
    int level = 0;
    int pos = d_colNr;
    QByteArray str;
    while( true )
    {
        while( pos < d_line.size() )
        {
            if( d_line[pos] == '(' && pos + 1 < d_line.size() && d_line[pos+1] == '*' )
            {
                level++;
                pos += 2;
            }else if( d_line[pos] == '*' && pos + 1 < d_line.size() && d_line[pos+1] == ')' )
            {
                level--;
                pos += 2;
                if( level == 0 )
                    break;
            }else
                pos++;
        }
        str += d_line.mid(d_colNr, pos - d_colNr);
        if( level == 0 || d_in->atEnd() )
            break;
        str += '\n';
        nextLine();
        pos = 0;
    }
    const int len = pos - d_colNr;
    Token t( level == 0 ? Tok_Comment : Tok_Invalid, startLine, startCol + 1, str.size(),
             level == 0 ? str : QByteArray("non-terminated comment") );
    t.d_sourcePath = d_sourcePath;
    d_colNr += len;
    return t;
}

Token Lexer::string()
{
    // single-line, no escapes; the value excludes the quotes
    int off = 1;
    while( true )
    {
        const char c = lookAhead(off);
        off++;
        if( c == '"' )
            break;
        if( c == 0 )
            return token( Tok_Invalid, off - 1, "non-terminated string" );
    }
    const QByteArray str = d_line.mid(d_colNr + 1, off - 2);
    return token( Tok_string, off, str );
}

Token Lexer::phrase()
{
    // single-line; the value includes the braces, the content is parsed by the phrase parser
    int off = 1;
    while( true )
    {
        const char c = lookAhead(off);
        off++;
        if( c == '}' )
            break;
        if( c == 0 )
            return token( Tok_Invalid, off - 1, "non-terminated phrase literal" );
    }
    return token( Tok_phrase, off, d_line.mid(d_colNr, off) );
}

void Lexer::countLine()
{
    if( !d_lineCounted )
        d_sloc++;
    d_lineCounted = true;
}


PhraseLexer::PhraseLexer(const QByteArray& text, const QString& sourcePath, quint32 row, quint32 col):
    d_text(text),d_sourcePath(sourcePath),d_row(row),d_col(col),d_pos(0)
{
}

Token PhraseLexer::nextToken()
{
    if( !d_buffer.isEmpty() )
        return d_buffer.takeFirst();
    else
        return nextTokenImp();
}

Token PhraseLexer::peekToken(quint8 lookAhead)
{
    Q_ASSERT( lookAhead > 0 );
    while( d_buffer.size() < lookAhead )
        d_buffer.push_back( nextTokenImp() );
    return d_buffer[ lookAhead - 1 ];
}

Token PhraseLexer::nextTokenImp()
{
    while( d_pos < d_text.size() && ::isspace(d_text[d_pos]) )
        d_pos++;
    if( d_pos >= d_text.size() )
        return token(KanPhrase::Tok_Eof, 0);
    const char ch = d_text[d_pos];
    if( ch >= 'a' && ch <= 'g' )
        return note();
    else if( ch == 'r' )
        return rest();
    else if( ch == 'o' && ::isdigit(lookAhead(1)) )
        return token(KanPhrase::Tok_octave, 2, d_text.mid(d_pos, 2));
    else if( ch == '!' )
        return dynamic();
    else if( ::isdigit(ch) )
    {
        int off = 1;
        while( ::isdigit(lookAhead(off)) )
            off++;
        return token(KanPhrase::Tok_integer, off, d_text.mid(d_pos, off));
    }
    int pos = d_pos;
    const KanPhrase::TokenType tt = KanPhrase::tokenTypeFromString(d_text, &pos);
    if( tt == KanPhrase::Tok_Invalid || pos == d_pos )
        return token(KanPhrase::Tok_Invalid, 1, QString("unexpected character '%1' in phrase").arg(ch).toUtf8());
    else
        return token(tt, pos - d_pos, d_text.mid(d_pos, pos - d_pos));
}

int PhraseLexer::lookAhead(int off) const
{
    if( d_pos + off < d_text.size() )
        return d_text[d_pos + off];
    else
        return 0;
}

Token PhraseLexer::token(quint16 tt, int len, const QByteArray& val)
{
    Token t(tt, d_row, d_col + d_pos, len, val);
    t.d_sourcePath = d_sourcePath;
    d_pos += len;
    return t;
}

int PhraseLexer::length(int off) const
{
    // length ::= digit {digit} {'.'}
    if( !::isdigit(lookAhead(off)) )
        return off;
    while( ::isdigit(lookAhead(off)) )
        off++;
    while( lookAhead(off) == '.' )
        off++;
    return off;
}

Token PhraseLexer::note()
{
    // note ::= ('a'..'g') ['#' | 'b'] [length] {'~' [length]}
    int off = 1;
    if( lookAhead(off) == '#' || lookAhead(off) == 'b' )
        off++;
    off = length(off);
    while( lookAhead(off) == '~' )
        off = length(off + 1);
    return token(KanPhrase::Tok_note, off, d_text.mid(d_pos, off));
}

Token PhraseLexer::rest()
{
    // rest ::= 'r' [length]
    const int off = length(1);
    return token(KanPhrase::Tok_rest, off, d_text.mid(d_pos, off));
}

Token PhraseLexer::dynamic()
{
    // dynamic ::= '!' ('ppp'|'pp'|'p'|'mp'|'mf'|'f'|'ff'|'fff' | digit {digit})
    int off = 1;
    if( ::isdigit(lookAhead(off)) )
    {
        while( ::isdigit(lookAhead(off)) )
            off++;
        return token(KanPhrase::Tok_dynamic, off, d_text.mid(d_pos, off));
    }
    while( ::isalpha(lookAhead(off)) )
        off++;
    const QByteArray name = d_text.mid(d_pos + 1, off - 1);
    static const char* names[] = { "ppp", "pp", "p", "mp", "mf", "f", "ff", "fff", 0 };
    for( int i = 0; names[i]; i++ )
    {
        if( name == names[i] )
            return token(KanPhrase::Tok_dynamic, off, d_text.mid(d_pos, off));
    }
    return token(KanPhrase::Tok_Invalid, off, "invalid dynamic mark");
}
