#ifndef KAN_ROWCOL_H
#define KAN_ROWCOL_H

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

#include <QString>
#include <QPair>

namespace Kan
{
    struct RowCol
    {
        enum { ROW_BIT_LEN = 19, COL_BIT_LEN = 32 - ROW_BIT_LEN - 1 };
        uint d_row : ROW_BIT_LEN; // supports 524k lines
        uint d_col : COL_BIT_LEN; // supports 4k chars per line
        uint unused : 1;
        RowCol():d_row(0),d_col(0),unused(0) {}
        RowCol( quint32 row, quint32 col ):d_row(row),d_col(col),unused(0) {}
        bool isValid() const { return d_row > 0 && d_col > 0; } // valid lines and cols start with 1
        bool operator==( const RowCol& rhs ) const { return d_row == rhs.d_row && d_col == rhs.d_col; }
        quint32 packed() const { return ( d_row << COL_BIT_LEN ) | d_col; }
    };
}

#endif // KAN_ROWCOL_H
