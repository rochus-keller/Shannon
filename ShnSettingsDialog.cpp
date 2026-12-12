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

#include "ShnSettingsDialog.h"
#include <QApplication>
#include <QDesktopWidget>
#include <QScreen>
#include <QFormLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QFontMetrics>
#include <QCheckBox>
#include <QLabel>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QVariant>
#include <QListWidget>
#include <QTableWidget>
#include <QComboBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QFileInfo>
using namespace Shn;

SettingsDialog::SettingsDialog(const SoundSettings& s, QWidget* parent):QDialog(parent)
{
    setWindowTitle(tr("Settings"));

    QVBoxLayout* v = new QVBoxLayout(this);
    QFormLayout* f = new QFormLayout();

    d_fonts = new QListWidget(this);
    d_fonts->addItems(s.fonts);
    f->addRow(tr("Soundfonts:"), d_fonts);

    addFontControls(v);

    d_master = spin(f, tr("Master volume (%):"), 0, 200, int(s.master * 100));
    d_room = spin(f, tr("Reverb room (%):"), 0, 100, int(s.room * 100));
    d_damp = spin(f, tr("Reverb damp (%):"), 0, 100, int(s.damp * 100));
    d_wet = spin(f, tr("Reverb wet (%):"), 0, 100, int(s.wet * 100));
    d_width = spin(f, tr("Reverb width (%):"), 0, 100, int(s.width * 100));
    d_look = spin(f, tr("Lookahead (ms):"), 10, 2000, s.lookahead);
    v->addLayout(f);

    d_apply = new QCheckBox(tr("apply to the current project too"), this);
    v->addWidget(d_apply);
    v->addWidget(new QLabel(tr("New projects inherit these settings."), this));

    QDialogButtonBox* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, Qt::Horizontal, this);
    connect(bb, SIGNAL(accepted()), this, SLOT(accept()));
    connect(bb, SIGNAL(rejected()), this, SLOT(reject()));
    v->addWidget(bb);
}

void SettingsDialog::addFontControls(QVBoxLayout* v)
{
    QHBoxLayout* h = new QHBoxLayout();
    QPushButton* add = new QPushButton(tr("Add"), this);
    QPushButton* remove = new QPushButton(tr("Remove"), this);
    QPushButton* up = new QPushButton(tr("Up"), this);
    QPushButton* down = new QPushButton(tr("Down"), this);

    h->addWidget(add);
    h->addWidget(remove);
    h->addWidget(up);
    h->addWidget(down);
    h->addStretch();

    connect(add, SIGNAL(clicked()), this, SLOT(onAddFont()));
    connect(remove, SIGNAL(clicked()), this, SLOT(onRemoveFont()));
    connect(up, SIGNAL(clicked()), this, SLOT(onFontUp()));
    connect(down, SIGNAL(clicked()), this, SLOT(onFontDown()));

    v->addLayout(h);
}

QSpinBox* SettingsDialog::spin(QFormLayout* f, const QString& label, int min, int max, int val)
{
    QSpinBox* sb = new QSpinBox(this);
    sb->setRange(min, max);
    sb->setValue(val);
    f->addRow(label, sb);
    return sb;
}

SoundSettings SettingsDialog::result() const
{
    SoundSettings r;
    for( int i = 0; i < d_fonts->count(); i++ )
        r.fonts.append(d_fonts->item(i)->text());
    r.master = d_master->value() / 100.0f;
    r.room = d_room->value() / 100.0f;
    r.damp = d_damp->value() / 100.0f;
    r.wet = d_wet->value() / 100.0f;
    r.width = d_width->value() / 100.0f;
    r.lookahead = d_look->value();
    return r;
}

bool SettingsDialog::applyToProject() const
{
    return d_apply->isChecked();
}

void SettingsDialog::onAddFont()
{
    const QStringList paths = QFileDialog::getOpenFileNames(this, tr("Add SoundFonts"), QString(), tr("SoundFonts (*.sf2 *.sf3)"));
    d_fonts->addItems(paths);
}

void SettingsDialog::onRemoveFont()
{
    delete d_fonts->takeItem(d_fonts->currentRow());
}

void SettingsDialog::onFontUp()
{
    const int row = d_fonts->currentRow();
    if( row <= 0 )
        return;

    QListWidgetItem* item = d_fonts->takeItem(row);
    d_fonts->insertItem(row - 1, item);
    d_fonts->setCurrentRow(row - 1);
}

void SettingsDialog::onFontDown()
{
    const int row = d_fonts->currentRow();
    if( row < 0 || row + 1 >= d_fonts->count() )
        return;

    QListWidgetItem* item = d_fonts->takeItem(row);
    d_fonts->insertItem(row + 1, item);
    d_fonts->setCurrentRow(row + 1);
}

SoundsDialog::SoundsDialog(const SoundSettings& settings, const QList<Sequencer::SoundRequest>& requests, const QStringList& resolvedFonts, QWidget* parent):
    QDialog(parent),d_paths(settings.fonts),d_settings(settings),d_requests(requests)
{
    setWindowTitle(tr("Sounds"));

    const QFontMetrics fm(font());
    resize(fm.averageCharWidth() * 120, fm.height() * 32);

    const QRect available = parent ? QApplication::desktop()->availableGeometry(parent) :
                                     QApplication::primaryScreen()->availableGeometry();
    resize(qMin(width(), int(available.width() * 0.9)),
           qMin(height(), int(available.height() * 0.9)));

    QVBoxLayout* v = new QVBoxLayout(this);
    QHBoxLayout* h = new QHBoxLayout();

    d_fonts = new QListWidget(this);
    d_fonts->addItems(d_paths);
    d_fonts->setSizeAdjustPolicy(QAbstractScrollArea::AdjustToContents);
    d_fonts->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    h->addWidget(d_fonts, 1);

    QVBoxLayout* controls = new QVBoxLayout();
    QPushButton* add = new QPushButton(tr("Add"), this);
    QPushButton* remove = new QPushButton(tr("Remove"), this);
    QPushButton* up = new QPushButton(tr("Up"), this);
    QPushButton* down = new QPushButton(tr("Down"), this);

    controls->addWidget(add);
    controls->addWidget(remove);
    controls->addWidget(up);
    controls->addWidget(down);
    controls->addStretch();

    h->addLayout(controls);
    v->addLayout(h);

    connect(add, SIGNAL(clicked()), this, SLOT(onAddFont()));
    connect(remove, SIGNAL(clicked()), this, SLOT(onRemoveFont()));
    connect(up, SIGNAL(clicked()), this, SLOT(onFontUp()));
    connect(down, SIGNAL(clicked()), this, SLOT(onFontDown()));

    d_index.load(resolvedFonts);
    d_table = new QTableWidget(requests.size(), 6, this);
    d_table->setHorizontalHeaderLabels(QStringList() << tr("Voice") << tr("Requested") << tr("Channel")
                                               << tr("Font") << tr("Sound") << tr("How"));
    for( int i = 0; i < d_table->columnCount(); i++ )
        d_table->horizontalHeader()->setSectionResizeMode(i, QHeaderView::ResizeToContents);
    d_table->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    for( int i = 0; i < requests.size(); i++ )
    {
        const Sequencer::SoundRequest& r = requests[i];

        d_table->setItem(i, 0, new QTableWidgetItem(r.voice));
        d_table->setItem(i, 1, new QTableWidgetItem(r.requested));
        d_table->setItem(i, 2, new QTableWidgetItem(QString::number(r.channel + 1)));
        d_table->setItem(i, 5, new QTableWidgetItem(r.how));

        QString font, sound;
        if( settings.sounds.contains(r.voice) )
        {
            font = settings.sounds.value(r.voice).font;
            sound = settings.sounds.value(r.voice).sound;
        }

        QComboBox* fc = new QComboBox(this);
        fc->addItem(tr("Auto"));
        fc->addItem(tr("Default"));
        fc->addItem(tr("General MIDI"));
        for( int j = 0; j < d_paths.size(); j++ )
            fc->addItem(QFileInfo(d_paths[j]).fileName());
        fc->setCurrentText(font.isEmpty() ? tr("Auto") : font);
        d_table->setCellWidget(i, 3, fc);
        connect(fc, SIGNAL(currentIndexChanged(int)), this, SLOT(onFontChanged(int)));
        updateSoundChoices(i, sound);
    }

    v->addWidget(d_table, 1);
    QDialogButtonBox* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                                Qt::Horizontal, this);
    connect(bb, SIGNAL(accepted()), this, SLOT(accept()));
    connect(bb, SIGNAL(rejected()), this, SLOT(reject()));
    v->addWidget(bb);
}

int SoundsDialog::fontIndex(const QString& name) const
{
    if( name.compare(tr("Default"), Qt::CaseInsensitive) == 0 )
        return 0;
    if( name.compare(tr("General MIDI"), Qt::CaseInsensitive) == 0 )
        return d_index.generalMidiFont();
    return d_index.findFont(name);
}

void SoundsDialog::updateSoundChoices(int row, const QString& current)
{
    QComboBox* fc = qobject_cast<QComboBox*>(d_table->cellWidget(row, 3));
    if( fc == 0 )
        return;

    QComboBox* sc = qobject_cast<QComboBox*>(d_table->cellWidget(row, 4));
    const QString old = current.isEmpty() && sc ? sc->currentText() : current;
    if( sc == 0 )
    {
        sc = new QComboBox(this);
        d_table->setCellWidget(row, 4, sc);
    }

    sc->clear();
    sc->addItem(tr("Auto"));
    const int fi = fontIndex(fc->currentText());
    const SoundFontInfo* f = d_index.font(fi);
    if( f )
        for( int i = 0; i < f->presets.size(); i++ )
            sc->addItem(f->presets[i].name);

    sc->setCurrentText(old.isEmpty() ? tr("Auto") : old);
}

void SoundsDialog::updateFontChoices()
{
    d_paths.clear();
    for( int i = 0; i < d_fonts->count(); i++ )
        d_paths.append(d_fonts->item(i)->text());
    QStringList resolved;
    for( int i = 0; i < d_paths.size(); i++ )
        resolved.append(QFileInfo(d_paths[i]).absoluteFilePath());
    d_index.load(resolved);
    for( int i = 0; i < d_table->rowCount(); i++ )
    {
        QComboBox* fc = qobject_cast<QComboBox*>(d_table->cellWidget(i, 3));
        if( fc == 0 )
            continue;

        const QString selected = fc->currentText();
        fc->blockSignals(true);
        fc->clear();
        fc->addItem(tr("Auto"));
        fc->addItem(tr("Default"));
        fc->addItem(tr("General MIDI"));
        for( int j = 0; j < d_paths.size(); j++ )
            fc->addItem(QFileInfo(d_paths[j]).fileName());
        fc->setCurrentText(selected);
        fc->blockSignals(false);
        updateSoundChoices(i);
    }
}

SoundSettings SoundsDialog::result() const
{
    SoundSettings result = d_settings;
    result.fonts = d_paths;
    for( int i = 0; i < d_requests.size(); i++ )
    {
        const QString voice = d_requests[i].voice;
        QComboBox* fc = qobject_cast<QComboBox*>(d_table->cellWidget(i, 3));
        QComboBox* sc = qobject_cast<QComboBox*>(d_table->cellWidget(i, 4));

        if( fc == 0 || sc == 0 || fc->currentText() == tr("Auto") || sc->currentText() == tr("Auto") )
            result.sounds.remove(voice);
        else
        {
            SoundSettings::SoundChoice choice;
            choice.font = fc->currentText();
            choice.sound = sc->currentText();
            const SoundSettings::SoundChoice old = d_settings.sounds.value(voice);
            if( old.font != choice.font || old.sound != choice.sound )
                result.sounds[voice] = choice;
        }
    }
    return result;
}

void SoundsDialog::onAddFont()
{
    const QStringList paths = QFileDialog::getOpenFileNames(this, tr("Add SoundFonts"), QString(), tr("SoundFonts (*.sf2 *.sf3)"));
    d_fonts->addItems(paths);
    updateFontChoices();
}

void SoundsDialog::onRemoveFont()
{
    delete d_fonts->takeItem(d_fonts->currentRow());
    updateFontChoices();
}

void SoundsDialog::onFontUp()
{
    const int row = d_fonts->currentRow();
    if( row <= 0 )
        return;

    QListWidgetItem* item = d_fonts->takeItem(row);
    d_fonts->insertItem(row - 1, item);
    d_fonts->setCurrentRow(row - 1);
    updateFontChoices();
}

void SoundsDialog::onFontDown()
{
    const int row = d_fonts->currentRow();
    if( row < 0 || row + 1 >= d_fonts->count() )
        return;

    QListWidgetItem* item = d_fonts->takeItem(row);
    d_fonts->insertItem(row + 1, item);
    d_fonts->setCurrentRow(row + 1);
    updateFontChoices();
}

void SoundsDialog::onFontChanged(int)
{
    QComboBox* fc = qobject_cast<QComboBox*>(sender());
    for( int row = 0; row < d_table->rowCount(); row++ )
    {
        if( d_table->cellWidget(row, 3) == fc )
        {
            updateSoundChoices(row);
            break;
        }
    }
}
