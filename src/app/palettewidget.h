// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QTreeWidget>

struct Catalog;

// The catalog's palette groups with their parts and fixtures; shown in the Components dock.
class PaletteWidget : public QTreeWidget
{
    Q_OBJECT
public:
    static constexpr int ItemIdRole = Qt::UserRole; // a part or fixture id

    explicit PaletteWidget(const Catalog &catalog, QWidget *parent = nullptr);

protected:
    void changeEvent(QEvent *event) override; // LanguageChange → retranslate()

private:
    void retranslate();

    const Catalog &m_catalog;
};
