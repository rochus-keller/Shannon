#ifndef SHNSETTINGSDIALOG_H
#define SHNSETTINGSDIALOG_H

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

#include <QDialog>
#include "ShnSound.h"
#include "ShnSequencer.h"

class QLineEdit;
class QSpinBox;
class QCheckBox;
class QFormLayout;
class QVBoxLayout;
class QListWidget;
class QTableWidget;

namespace Shn
{
    class SettingsDialog : public QDialog
    {
        Q_OBJECT
    public:
        SettingsDialog(const SoundSettings&, QWidget* parent = 0);
        SoundSettings result() const;
        bool applyToProject() const;

    protected slots:
        void onAddFont();
        void onRemoveFont();
        void onFontUp();
        void onFontDown();

    protected:
        void addFontControls(QVBoxLayout*);
    private:
        QListWidget* d_fonts;
        QSpinBox* spin(QFormLayout*, const QString& label, int min, int max, int val);
        QSpinBox* d_master, *d_room, *d_damp, *d_wet, *d_width, *d_look;
        QCheckBox* d_apply;
    };

    class SoundsDialog : public QDialog
    {
        Q_OBJECT
    public:
        SoundsDialog(const SoundSettings&, const QList<Sequencer::SoundRequest>&,
                     const QStringList& resolvedFonts, QWidget* parent = 0);
        SoundSettings result() const;

    protected slots:
        void onAddFont();
        void onRemoveFont();
        void onFontUp();
        void onFontDown();
        void onFontChanged(int);

    protected:
        void updateFontChoices();
        void updateSoundChoices(int row, const QString& current = QString());
        int fontIndex(const QString&) const;

    private:
        QListWidget* d_fonts;
        QTableWidget* d_table;
        QStringList d_paths;
        SoundIndex d_index;
        SoundSettings d_settings;
        QList<Sequencer::SoundRequest> d_requests;
    };
}

#endif // SHNSETTINGSDIALOG_H
