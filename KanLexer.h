#ifndef KAN_LEXER_H
#define KAN_LEXER_H

/*
*  Copyright (C) 2025 Rochus Keller (me@rochus-keller.ch)
*
*  This file is part of the Kanon algorithmic composition language project.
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

// Adopted from Luon

#include <QObject>
#include "KanToken.h"
#include "KanPhraseTokenType.h"

class QIODevice;

namespace Kan
{
    class Lexer : public QObject
    {
    public:
        explicit Lexer(QObject *parent = 0);

        void setStream( QIODevice*, const QString& sourcePath );
        bool setStream(const QString& sourcePath);
        void setIgnoreComments( bool b ) { d_ignoreComments = b; }

        Token nextToken();
        Token peekToken(quint8 lookAhead = 1);
        QList<Token> tokens( const QByteArray& code, const QString& path = QString() );
        quint32 getSloc() const { return d_sloc; }
        QString getSource() const { return d_sourcePath; }

        static bool isAscii( const QByteArray& str );
    protected:
        Token nextTokenImp();
        int skipWhiteSpace();
        void nextLine();
        int lookAhead(int off = 1) const;
        Token token(TokenType tt, int len = 1, const QByteArray &val = QByteArray());
        Token ident();
        Token number();
        Token comment();
        Token string();
        Token phrase();
        void countLine();
    private:
        QIODevice* d_in;
        quint32 d_lineNr;
        quint16 d_colNr;
        QString d_sourcePath;
        QByteArray d_line;
        QList<Token> d_buffer;
        quint32 d_sloc; // number of lines of code without empty or comment lines
        bool d_ignoreComments;
        bool d_lineCounted;
    };

    class PhraseLexer
    {
    public:
        PhraseLexer(const QByteArray& text, const QString& sourcePath, quint32 row, quint32 col);

        Token nextToken();
        Token peekToken(quint8 lookAhead = 1);
    protected:
        Token nextTokenImp();
        int lookAhead(int off = 1) const;
        Token token(quint16 tt, int len, const QByteArray& val = QByteArray());
        int length(int off) const;
        Token note();
        Token rest();
        Token dynamic();
    private:
        QByteArray d_text;
        QString d_sourcePath;
        quint32 d_row, d_col;
        int d_pos;
        QList<Token> d_buffer;
    };

}

#endif // KAN_LEXER_H
