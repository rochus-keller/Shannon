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

#include "KanToken.h"
#include <QHash>
using namespace Kan;

static QHash<QByteArray,QByteArray> d_symbols;

bool Token::isValid() const
{
    return d_type != Tok_Eof && d_type != Tok_Invalid;
}

bool Token::isEof() const
{
    return d_type == Tok_Eof;
}

const char*Token::getName() const
{
    return tokenTypeName( d_type );
}

const char*Token::getString() const
{
    return tokenTypeString(d_type);
}

QByteArray Token::getSymbol(const QByteArray& str)
{
    if( str.isEmpty() )
        return str;
    QByteArray& sym = d_symbols[str];
    if( sym.isEmpty() )
        sym = str;
    return sym;
}
