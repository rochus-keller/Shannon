#ifndef KAN_TOKEN_H
#define KAN_TOKEN_H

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

// from Luon

#include <QString>
#include <QList>
#include "KanTokenType.h"
#include "KanPhraseTokenType.h"
#include "KanRowCol.h"

namespace Kan
{
    struct Token
    {
#ifdef _DEBUG
        union
        {
        int d_type; // TokenType
        TokenType d_tokenType;
        KanPhrase::TokenType d_phraseTT;
        };
#else
        quint16 d_type; // TokenType
#endif
        quint16 d_len;
        uint d_lineNr : RowCol::ROW_BIT_LEN;
        uint d_colNr : RowCol::COL_BIT_LEN;
        QByteArray d_val;
        QString d_sourcePath;
        Token(quint16 t = Tok_Invalid, quint32 line = 0, quint16 col = 0, quint16 len = 0, const QByteArray& val = QByteArray() ):
            d_type(t),d_len(len),d_lineNr(line),d_colNr(col),d_val(val){}
        bool isValid() const;
        bool isEof() const;
        const char* getName() const;
        const char* getString() const;
        RowCol toRowCol() const { return RowCol(d_lineNr,d_colNr); }
        static QByteArray getSymbol( const QByteArray& );
    };
    typedef QList<Token> TokenList;
}

#endif // KAN_TOKEN_H
