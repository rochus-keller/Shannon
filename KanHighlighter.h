#ifndef KANHIGHLIGHTER_H
#define KANHIGHLIGHTER_H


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

#include <QSyntaxHighlighter>
#include <QSet>

namespace Kan
{
    class Highlighter : public QSyntaxHighlighter
    {
    public:
        explicit Highlighter(QTextDocument *parent = 0);
        void addBuiltIn(const QByteArray& bi); // case-insensitive

    protected:
        QTextCharFormat formatForCategory(int c) const { return d_format[c]; }
        void highlightTokens(const QString& text, int start, int len);

        // overrides
        void highlightBlock(const QString &text);

    private:
        enum Category { C_Num, C_Str, C_Kw, C_Type, C_Ident, C_Op, C_Phrase, C_Cmt, C_Max };
        QTextCharFormat d_format[C_Max];
        QSet<QByteArray> d_builtins;
    };

    class LogPainter : public QSyntaxHighlighter
    {
    public:
        explicit LogPainter(QTextDocument *parent = 0);
    protected:
        void highlightBlock(const QString &text);
    };
}

#endif // KANHIGHLIGHTER_H
