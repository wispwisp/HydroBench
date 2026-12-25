// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QTreeWidget>

struct Catalog;
struct PaletteGroup;

// The catalog's palette groups with their parts and fixtures; shown in the Components dock.
class PaletteWidget : public QTreeWidget
{
    Q_OBJECT
public:
    static constexpr int ItemIdRole = Qt::UserRole; // a part or fixture id
    // drag data: the part id as UTF-8
    static constexpr char PartMimeType[] = // NOLINT(modernize-avoid-c-arrays)
            "application/x-hydrobench-part";
    // drag data: the fixture id as UTF-8
    static constexpr char FixtureMimeType[] = // NOLINT(modernize-avoid-c-arrays)
            "application/x-hydrobench-fixture";

    explicit PaletteWidget(const Catalog &catalog, QWidget *parent = nullptr);
    // Lists the catalog's engineering groups while shown; false at construction.
    void setEngineeringDetails(bool shown);
    [[nodiscard]] QStringList mimeTypes() const override;
    // the first part or fixture row's drag data, under PartMimeType or FixtureMimeType
    [[nodiscard]] QMimeData *mimeData(const QList<QTreeWidgetItem *> &items) const override;

protected:
    void changeEvent(QEvent *event) override; // LanguageChange → retranslate()
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;

private:
    void insertGroup(int index, const PaletteGroup &entries);
    void retranslate();
    void dragItem(QTreeWidgetItem *item);

    const Catalog &m_catalog;
    QTreeWidgetItem *m_pressedItem = nullptr; // a part or fixture row under a press that may
                                              // become a drag
    QPoint m_pressPos;
    bool m_engineeringDetails = false;
};
