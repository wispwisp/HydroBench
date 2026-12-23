// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/partslist.h"

#include <QString>
#include <QWidget>

#include <array>

class Project;
class QComboBox;
class QLabel;
class QPushButton;
class QTableWidget;
struct PartsTable;

// The Parts list dock's contents: a brand selector per group, the CSV and PDF exports and the
// table. Follows every project change and the language.
class PartsListPanel : public QWidget
{
    Q_OBJECT
public:
    explicit PartsListPanel(const Project &project, QWidget *parent = nullptr);
    void setProjectName(const QString &name); // "" while untitled
    [[nodiscard]] Brands brands() const;
    bool savePdf(const QString &path); // false: exportErrorBox was shown
    bool saveCsv(const QString &path);

protected:
    void changeEvent(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override; // the table's width

private:
    struct Selector
    {
        BrandGroup group;
        QLabel *label = nullptr;
        QComboBox *combo = nullptr;
    };

    void retranslateUi();
    void rebuild();
    void fitColumns();
    void chooseAndSave(bool pdf);
    [[nodiscard]] PartsTable exportTable() const;
    [[nodiscard]] QString exportName() const; // the project's, or "Untitled"
    void showError(const QString &path, const QString &error);

    const Project &m_project;
    QString m_name;
    std::array<Selector, 3> m_selectors{ { { .group = BrandGroup::Plumbing },
                                           { .group = BrandGroup::LeakProtection },
                                           { .group = BrandGroup::Sealing } } };
    QPushButton *m_savePdf = nullptr;
    QPushButton *m_saveCsv = nullptr;
    QTableWidget *m_table = nullptr;
    bool m_fitting = false;
};
