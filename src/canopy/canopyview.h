#pragma once

#include "canopyart.h"
#include "canopyfield.h"
#include "gameview.h"

#include <QImage>
#include <QSet>

class FramePacer;

class CanopyView : public GameView
{
    Q_OBJECT

public:
    explicit CanopyView(QWidget* parent = nullptr);

    QList<QAction*> gameActions() override { return m_actions; }
    QString rulesText() const override;
    double smallestCardWidth() const override { return 0.0; }
    void activate() override;
    void deactivate() override;
    // One turn is one second flown by the pilot, with the live clock held.
    bool advanceForShot(int turns) override;
    CanopyField& fieldForTest() { return m_field; }

protected:
    QSize sizeHint() const override { return { 900, 560 }; }
    QSize minimumSizeHint() const override { return { 480, 320 }; }
    void paintEvent(QPaintEvent*) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    bool canCancelWithEscape() const override { return m_started && !m_field.over(); }

private:
    void refresh();
    void tick(double seconds);
    void paintScene();
    QPointF project(double across, double up, double ahead) const;
    double sizeAt(double ahead) const;
    void paintHud(QPainter& p, const QRectF& area) const;
    int best() const;

    CanopyField m_field;
    FramePacer* m_pacer;
    QAction* m_pause;
    QList<QAction*> m_actions;
    QSet<int> m_keys;
    bool m_active = false;
    bool m_started = false;
    bool m_heldForShot = false;
    bool m_fire = false;
    QString m_status;
    QList<int> m_table;
    int m_rank = -1;
    QImage m_scene, m_day, m_night, m_cockpit;
    CanopyArt::Set m_twilight;
    struct Burst {
        CanopyField::Position at;
        double age;
    };
    std::vector<Burst> m_bursts;
    double m_flash = 0;
    double m_bonusTime = 0;
    int m_bonus = 0;
};
