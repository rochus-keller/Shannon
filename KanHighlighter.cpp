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

// Adopted from LnHighlighter

#include "KanHighlighter.h"
#include "KanLexer.h"
using namespace Kan;

Highlighter::Highlighter(QTextDocument* parent) :
    QSyntaxHighlighter(parent)
{
    for( int i = 0; i < C_Max; i++ )
    {
        d_format[i].setFontWeight(QFont::Normal);
        d_format[i].setForeground(Qt::black);
        d_format[i].setBackground(Qt::transparent);
    }
    d_format[C_Num].setForeground(QColor(0, 153, 153));
    d_format[C_Str].setForeground(QColor(208, 16, 64));
    d_format[C_Cmt].setForeground(QColor(153, 153, 136));
    d_format[C_Kw].setForeground(QColor(68, 85, 136));
    d_format[C_Kw].setFontWeight(QFont::Bold);
    d_format[C_Op].setForeground(QColor(153, 0, 0));
    d_format[C_Op].setFontWeight(QFont::Bold);
    d_format[C_Type].setForeground(QColor(153, 0, 115));
    d_format[C_Type].setFontWeight(QFont::Bold);
    d_format[C_Phrase].setForeground(QColor(0, 110, 0));
    d_format[C_Phrase].setBackground(QColor(235, 250, 235));
}

void Highlighter::addBuiltIn(const QByteArray& bi)
{
    d_builtins << bi.toUpper();
}

void Highlighter::highlightTokens(const QString& text, int start, int len)
{
    if( len <= 0 )
        return;
    Lexer lex;
    lex.setIgnoreComments(false);
    QList<Token> tokens = lex.tokens(text.mid(start, len).toUtf8());
    for( int i = 0; i < tokens.size(); ++i )
    {
        const Token& t = tokens[i];
        QTextCharFormat f;
        if( t.d_type == Tok_string )
            f = formatForCategory(C_Str);
        else if( t.d_type == Tok_phrase )
            f = formatForCategory(C_Phrase);
        else if( t.d_type == Tok_real || t.d_type == Tok_integer || t.d_type == Tok_duration )
            f = formatForCategory(C_Num);
        else if( t.d_type == Tok_Comment )
            f = formatForCategory(C_Cmt);
        else if( tokenTypeIsLiteral(t.d_type) )
            f = formatForCategory(C_Op);
        else if( tokenTypeIsKeyword(t.d_type) )
            f = formatForCategory(C_Kw);
        else if( t.d_type == Tok_ident && d_builtins.contains(t.d_val.toUpper()) )
            f = formatForCategory(C_Type);
        if( f.isValid() )
            setFormat( start + t.d_colNr - 1, t.d_len, f );
    }
}

void Highlighter::highlightBlock(const QString& text)
{
    // block state = nesting depth of an open (* *) comment
    int depth = qMax(previousBlockState(), 0);
    int segStart = 0, cmtStart = 0;
    int i = 0;
    const int n = text.size();
    while( i < n )
    {
        const QChar c = text[i];
        if( depth > 0 )
        {
            if( c == '(' && i + 1 < n && text[i+1] == '*' )
            {
                depth++;
                i += 2;
            }else if( c == '*' && i + 1 < n && text[i+1] == ')' )
            {
                depth--;
                i += 2;
                if( depth == 0 )
                {
                    setFormat( cmtStart, i - cmtStart, formatForCategory(C_Cmt) );
                    segStart = i;
                }
            }else
                i++;
        }else if( c == '"' || c == '{' )
        {
            const QChar end = c == '"' ? QChar('"') : QChar('}');
            i++;
            while( i < n && text[i] != end )
                i++;
            i++;
        }else if( c == '(' && i + 1 < n && text[i+1] == '*' )
        {
            highlightTokens(text, segStart, i - segStart);
            cmtStart = i;
            depth = 1;
            i += 2;
        }else
            i++;
    }
    if( depth > 0 )
        setFormat( cmtStart, n - cmtStart, formatForCategory(C_Cmt) );
    else
        highlightTokens(text, segStart, n - segStart);
    setCurrentBlockState(depth);
}

LogPainter::LogPainter(QTextDocument* parent):QSyntaxHighlighter(parent)
{
}

void LogPainter::highlightBlock(const QString& text)
{
    QColor c = Qt::black;
    if( text.startsWith("WRN:") )
        c = Qt::blue;
    else if( text.startsWith("ERR:") )
        c = Qt::red;
    setFormat( 0, text.size(), c );
}
