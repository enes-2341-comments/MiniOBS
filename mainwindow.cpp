#include "mainwindow.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QColorDialog>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFontDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLinearGradient>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRandomGenerator>
#include <QScreen>
#include <QScrollArea>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStatusBar>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>
#include <QtMath>

namespace {

QPoint mouseEventPos(const QMouseEvent *e) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return e->position().toPoint();
#else
    return e->pos();
#endif
}

QString sourceTypeToString(SourceType t) {
    switch (t) {
    case SourceType::DisplayCapture: return "Ekran Yakalama";
    case SourceType::TextOverlay:    return "Metin";
    case SourceType::ImageSource:    return "Görsel";
    case SourceType::ColorSource:    return "Renk Kaynağı";
    case SourceType::ClockOverlay:   return "Canlı Saat";
    case SourceType::TestCamera:     return "Kamera Katmanı";
    }
    return "Bilinmeyen";
}

QString sourceTypeIconTag(SourceType t) {
    switch (t) {
    case SourceType::DisplayCapture: return "[EKRAN]";
    case SourceType::TextOverlay:    return "[METİN]";
    case SourceType::ImageSource:    return "[GÖRSEL]";
    case SourceType::ColorSource:    return "[RENK]";
    case SourceType::ClockOverlay:   return "[SAAT]";
    case SourceType::TestCamera:     return "[KAMERA]";
    }
    return "[KAYNAK]";
}

} // namespace

// ============================================================================
// CanvasWidget UYGULAMASI
// ============================================================================

CanvasWidget::CanvasWidget(bool interactive, QWidget *parent)
    : QWidget(parent), m_interactive(interactive) {
    setMinimumSize(320, 180);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMouseTracking(true);
    setAutoFillBackground(false);
}

void CanvasWidget::setCanvasSize(int w, int h) {
    m_canvasW = qMax(320, w);
    m_canvasH = qMax(180, h);
    update();
}

void CanvasWidget::setScene(Scene *scene) {
    m_scene = scene;
    if (!m_scene || m_selectedIndex >= m_scene->sources.size()) {
        m_selectedIndex = -1;
    }
    update();
}

void CanvasWidget::setScreenFrames(const QVector<QPixmap> &frames) {
    m_screenFrames = frames;
    update();
}

void CanvasWidget::setSelectedIndex(int index) {
    m_selectedIndex = index;
    update();
}

void CanvasWidget::setShowGrid(bool show) {
    m_showGrid = show;
    update();
}

void CanvasWidget::setSnapToEdges(bool snap) {
    m_snapToEdges = snap;
}

void CanvasWidget::setBadge(const QString &text, const QColor &color) {
    m_badgeText = text;
    m_badgeColor = color;
    update();
}

void CanvasWidget::startTransition(const QImage &fromFrame, TransitionType type, int durationMs) {
    if (type == TransitionType::Cut || durationMs <= 0 || fromFrame.isNull()) {
        m_inTransition = false;
        update();
        return;
    }
    m_transitionFrom = fromFrame;
    m_transitionType = type;
    m_transitionDuration = durationMs;
    m_inTransition = true;
    m_transitionTimer.start();
    update();
}

QImage CanvasWidget::renderSceneToImage(const Scene &scene,
                                        int canvasW,
                                        int canvasH,
                                        const QVector<QPixmap> &screenFrames) {
    QImage out(canvasW, canvasH, QImage::Format_ARGB32);
    out.fill(QColor(12, 13, 16));

    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    // OBS kuralı: sources[0] en üsttedir, bu yüzden sondan başa çiziyoruz
    for (int i = scene.sources.size() - 1; i >= 0; --i) {
        const SourceItem &src = scene.sources[i];
        if (!src.visible) continue;

        p.save();
        p.setOpacity(qBound(0.0, src.opacity, 1.0));

        QPointF center = src.rect.center();
        if (!qFuzzyIsNull(src.rotation)) {
            p.translate(center);
            p.rotate(src.rotation);
            p.translate(-center);
        }

        switch (src.type) {
        case SourceType::DisplayCapture: {
            if (src.screenIndex >= 0 && src.screenIndex < screenFrames.size()
                && !screenFrames[src.screenIndex].isNull()) {
                p.drawPixmap(src.rect.toRect(), screenFrames[src.screenIndex]);
            } else {
                p.fillRect(src.rect, QColor(24, 28, 36));
                p.setPen(QColor(160, 170, 190));
                p.setFont(QFont("Segoe UI", 28, QFont::Bold));
                p.drawText(src.rect, Qt::AlignCenter,
                           QString("Ekran #%1 Sinyali Bekleniyor...").arg(src.screenIndex + 1));
            }
            break;
        }
        case SourceType::ColorSource: {
            QLinearGradient grad(src.rect.topLeft(), src.rect.bottomRight());
            grad.setColorAt(0.0, src.color);
            grad.setColorAt(1.0, src.color.darker(135));
            p.fillRect(src.rect, grad);
            break;
        }
        case SourceType::ImageSource: {
            if (!src.cachedPixmap.isNull()) {
                p.drawPixmap(src.rect.toRect(), src.cachedPixmap);
            } else {
                p.fillRect(src.rect, QColor(42, 46, 56));
                p.setPen(QPen(QColor(110, 120, 140), 3, Qt::DashLine));
                p.drawRect(src.rect.adjusted(4, 4, -4, -4));
                p.setPen(Qt::white);
                p.setFont(QFont("Segoe UI", 22));
                p.drawText(src.rect, Qt::AlignCenter, "Görsel Seçilmedi\n(Çift Tıkla -> Özellikler)");
            }
            break;
        }
        case SourceType::TextOverlay: {
            if (src.bgColor.alpha() > 0) {
                p.setBrush(src.bgColor);
                p.setPen(Qt::NoPen);
                p.drawRoundedRect(src.rect, 12, 12);
            }
            p.setFont(src.font);
            // Hafif gölge
            p.setPen(QColor(0, 0, 0, 180));
            p.drawText(src.rect.translated(3, 3), Qt::AlignCenter | Qt::TextWordWrap, src.textContent);
            // Asıl metin
            p.setPen(src.color);
            p.drawText(src.rect, Qt::AlignCenter | Qt::TextWordWrap, src.textContent);
            break;
        }
        case SourceType::ClockOverlay: {
            if (src.bgColor.alpha() > 0) {
                p.setBrush(src.bgColor);
                p.setPen(QPen(QColor(60, 109, 240, 180), 3));
                p.drawRoundedRect(src.rect, 10, 10);
            }
            QString timeStr = QDateTime::currentDateTime().toString(
                src.clockFormat.isEmpty() ? "HH:mm:ss" : src.clockFormat);
            p.setFont(src.font);
            p.setPen(src.color);
            p.drawText(src.rect, Qt::AlignCenter, timeStr);
            break;
        }
        case SourceType::TestCamera: {
            // SMPTE benzeri yayın kamera test sinyali + çerçeve
            const QVector<QColor> bars = {
                QColor(192, 192, 192), QColor(192, 192, 0), QColor(0, 192, 192),
                QColor(0, 192, 0), QColor(192, 0, 192), QColor(192, 0, 0), QColor(0, 0, 192)
            };
            double bw = src.rect.width() / bars.size();
            for (int b = 0; b < bars.size(); ++b) {
                QRectF barRect(src.rect.left() + b * bw, src.rect.top(),
                               bw + 1.0, src.rect.height() * 0.72);
                p.fillRect(barRect, bars[b]);
            }
            QRectF lowerBar(src.rect.left(), src.rect.top() + src.rect.height() * 0.72,
                            src.rect.width(), src.rect.height() * 0.28);
            p.fillRect(lowerBar, QColor(20, 22, 28));
            p.setPen(QPen(QColor(230, 60, 60), 4));
            p.drawRect(src.rect.adjusted(2, 2, -2, -2));
            p.setPen(Qt::white);
            p.setFont(QFont("Consolas", 20, QFont::Bold));
            p.drawText(lowerBar, Qt::AlignCenter, "KAMERA KATMANI // CANLI TEST SİNYALİ");
            break;
        }
        }

        // Hızlı parlaklık filtresi
        if (!qFuzzyIsNull(src.brightness)) {
            int alpha = qBound(0, static_cast<int>(qAbs(src.brightness) * 180), 200);
            QColor overlay = (src.brightness > 0.0) ? QColor(255, 255, 255, alpha)
                                                    : QColor(0, 0, 0, alpha);
            p.fillRect(src.rect, overlay);
        }

        p.restore();
    }

    p.end();
    return out;
}

QRectF CanvasWidget::viewportRect() const {
    const int margin = 18;
    const double availW = qMax(10, width() - margin * 2);
    const double availH = qMax(10, height() - margin * 2);
    const double targetRatio = static_cast<double>(m_canvasW) / static_cast<double>(m_canvasH);

    double drawW = availW;
    double drawH = drawW / targetRatio;
    if (drawH > availH) {
        drawH = availH;
        drawW = drawH * targetRatio;
    }

    double x = (width() - drawW) * 0.5;
    double y = (height() - drawH) * 0.5;
    return QRectF(x, y, drawW, drawH);
}

QPointF CanvasWidget::widgetToCanvas(const QPoint &pt) const {
    QRectF vp = viewportRect();
    double nx = (pt.x() - vp.left()) / vp.width();
    double ny = (pt.y() - vp.top()) / vp.height();
    return QPointF(nx * m_canvasW, ny * m_canvasH);
}

QPointF CanvasWidget::canvasToWidget(const QPointF &pt) const {
    QRectF vp = viewportRect();
    return QPointF(vp.left() + (pt.x() / m_canvasW) * vp.width(),
                   vp.top() + (pt.y() / m_canvasH) * vp.height());
}

QRectF CanvasWidget::canvasToWidgetRect(const QRectF &r) const {
    QPointF tl = canvasToWidget(r.topLeft());
    QPointF br = canvasToWidget(r.bottomRight());
    return QRectF(tl, br);
}

CanvasWidget::HandlePos CanvasWidget::hitTestHandle(const QPoint &widgetPt,
                                                    const QRectF &sourceCanvasRect) const {
    QRectF wr = canvasToWidgetRect(sourceCanvasRect);
    const double r = 7.0;

    auto nearPt = [&](const QPointF &p) {
        return qAbs(widgetPt.x() - p.x()) <= r && qAbs(widgetPt.y() - p.y()) <= r;
    };

    if (nearPt(wr.topLeft())) return TopLeft;
    if (nearPt(wr.topRight())) return TopRight;
    if (nearPt(wr.bottomLeft())) return BottomLeft;
    if (nearPt(wr.bottomRight())) return BottomRight;
    if (nearPt(QPointF(wr.center().x(), wr.top()))) return Top;
    if (nearPt(QPointF(wr.center().x(), wr.bottom()))) return Bottom;
    if (nearPt(QPointF(wr.left(), wr.center().y()))) return Left;
    if (nearPt(QPointF(wr.right(), wr.center().y()))) return Right;
    if (wr.contains(widgetPt)) return Move;
    return None;
}

int CanvasWidget::hitTestSource(const QPointF &canvasPt) const {
    if (!m_scene) return -1;
    // En üstteki görünür katmandan aşağıya doğru kontrol et
    for (int i = 0; i < m_scene->sources.size(); ++i) {
        const auto &src = m_scene->sources[i];
        if (src.visible && src.rect.contains(canvasPt)) {
            return i;
        }
    }
    return -1;
}

void CanvasWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    // Arka plan boşluğu (OBS koyu gri çalışma alanı)
    p.fillRect(rect(), QColor(24, 25, 30));

    QRectF vp = viewportRect();

    // Tuval gölgesi ve çerçevesi
    p.fillRect(vp.adjusted(-2, -2, 2, 2), QColor(10, 10, 12));

    if (m_scene) {
        QImage currentFrame = renderSceneToImage(*m_scene, m_canvasW, m_canvasH, m_screenFrames);

        if (m_inTransition) {
            double progress = static_cast<double>(m_transitionTimer.elapsed()) / qMax(1, m_transitionDuration);
            if (progress >= 1.0) {
                m_inTransition = false;
                p.drawImage(vp, currentFrame);
            } else {
                p.save();
                p.setClipRect(vp);
                if (m_transitionType == TransitionType::Fade) {
                    p.drawImage(vp, m_transitionFrom);
                    p.setOpacity(progress);
                    p.drawImage(vp, currentFrame);
                } else if (m_transitionType == TransitionType::SlideLeft) {
                    double offset = vp.width() * progress;
                    p.drawImage(vp.translated(-offset, 0), m_transitionFrom);
                    p.drawImage(vp.translated(vp.width() - offset, 0), currentFrame);
                } else {
                    p.drawImage(vp, currentFrame);
                }
                p.restore();
            }
        } else {
            p.drawImage(vp, currentFrame);
        }
    } else {
        p.fillRect(vp, Qt::black);
    }

    // Hizalama Izgarası (Grid) ve Güvenli Yayın Alanı
    if (m_showGrid) {
        p.save();
        p.setClipRect(vp);
        p.setPen(QPen(QColor(255, 255, 255, 45), 1, Qt::DotLine));
        for (int i = 1; i < 6; ++i) {
            double gx = vp.left() + (vp.width() * i / 6.0);
            double gy = vp.top() + (vp.height() * i / 6.0);
            p.drawLine(QPointF(gx, vp.top()), QPointF(gx, vp.bottom()));
            p.drawLine(QPointF(vp.left(), gy), QPointF(vp.right(), gy));
        }
        // Merkez artısı
        p.setPen(QPen(QColor(60, 150, 255, 90), 1, Qt::DashLine));
        p.drawLine(QPointF(vp.center().x(), vp.top()), QPointF(vp.center().x(), vp.bottom()));
        p.drawLine(QPointF(vp.left(), vp.center().y()), QPointF(vp.right(), vp.center().y()));
        p.restore();
    }

    // Seçili Kaynağın OBS Kırmızı Çerçevesi ve Boyutlandırma Tutamaçları
    if (m_interactive && m_scene && m_selectedIndex >= 0 && m_selectedIndex < m_scene->sources.size()) {
        const SourceItem &sel = m_scene->sources[m_selectedIndex];
        if (sel.visible) {
            QRectF wr = canvasToWidgetRect(sel.rect);
            QColor boxColor = sel.locked ? QColor(140, 145, 160) : QColor(235, 55, 55);

            p.setPen(QPen(boxColor, 2));
            p.setBrush(Qt::NoBrush);
            p.drawRect(wr);

            if (!sel.locked) {
                const QVector<QPointF> handles = {
                    wr.topLeft(), QPointF(wr.center().x(), wr.top()), wr.topRight(),
                    QPointF(wr.right(), wr.center().y()), wr.bottomRight(),
                    QPointF(wr.center().x(), wr.bottom()), wr.bottomLeft(),
                    QPointF(wr.left(), wr.center().y())
                };
                p.setBrush(QColor(255, 255, 255));
                p.setPen(QPen(boxColor, 1.5));
                for (const auto &hp : handles) {
                    p.drawRect(QRectF(hp.x() - 4.5, hp.y() - 4.5, 9.0, 9.0));
                }
            }

            // Üstte küçük kaynak etiketi
            QString tag = sel.name + (sel.locked ? " [KİLİTLİ]" : "");
            QFont tagFont("Segoe UI", 8, QFont::Bold);
            p.setFont(tagFont);
            QFontMetrics fm(tagFont);
            QRectF tagRect(wr.left(), wr.top() - 20, fm.horizontalAdvance(tag) + 12, 18);
            p.fillRect(tagRect, boxColor);
            p.setPen(Qt::white);
            p.drawText(tagRect, Qt::AlignCenter, tag);
        }
    }

    // Tuval Dış Sınırı
    p.setPen(QPen(QColor(65, 70, 85), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRect(vp);

    // Stüdyo Modu Rozeti (ÖNİZLEME / PROGRAM)
    if (!m_badgeText.isEmpty()) {
        QFont bf("Segoe UI", 9, QFont::Bold);
        p.setFont(bf);
        QFontMetrics fm(bf);
        QRectF br(vp.left() + 10, vp.top() + 10, fm.horizontalAdvance(m_badgeText) + 18, 22);
        p.setBrush(m_badgeColor);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(br, 4, 4);
        p.setPen(Qt::white);
        p.drawText(br, Qt::AlignCenter, m_badgeText);
    }
}

void CanvasWidget::mousePressEvent(QMouseEvent *event) {
    if (!m_interactive || !m_scene || event->button() != Qt::LeftButton) return;

    QPoint wPt = mouseEventPos(event);
    QPointF cPt = widgetToCanvas(wPt);

    // Önce halihazırda seçili olanın tutamaçlarına mı basıldı?
    if (m_selectedIndex >= 0 && m_selectedIndex < m_scene->sources.size()) {
        const auto &sel = m_scene->sources[m_selectedIndex];
        if (sel.visible && !sel.locked) {
            HandlePos hp = hitTestHandle(wPt, sel.rect);
            if (hp != None) {
                m_activeHandle = hp;
                m_dragStartCanvas = cPt;
                m_dragOrigRect = sel.rect;
                return;
            }
        }
    }

    // Yeni bir kaynak seç
    int hit = hitTestSource(cPt);
    m_selectedIndex = hit;
    emit sourceSelected(hit);

    if (hit >= 0 && !m_scene->sources[hit].locked) {
        m_activeHandle = Move;
        m_dragStartCanvas = cPt;
        m_dragOrigRect = m_scene->sources[hit].rect;
    } else {
        m_activeHandle = None;
    }
    update();
}

void CanvasWidget::mouseMoveEvent(QMouseEvent *event) {
    if (!m_interactive || !m_scene) return;

    QPoint wPt = mouseEventPos(event);
    QPointF cPt = widgetToCanvas(wPt);

    if (m_activeHandle == None) {
        // İmleç şeklini güncelle
        if (m_selectedIndex >= 0 && m_selectedIndex < m_scene->sources.size()) {
            const auto &sel = m_scene->sources[m_selectedIndex];
            if (sel.visible && !sel.locked) {
                switch (hitTestHandle(wPt, sel.rect)) {
                case TopLeft: case BottomRight: setCursor(Qt::SizeFDiagCursor); return;
                case TopRight: case BottomLeft: setCursor(Qt::SizeBDiagCursor); return;
                case Top: case Bottom:          setCursor(Qt::SizeVerCursor); return;
                case Left: case Right:          setCursor(Qt::SizeHorCursor); return;
                case Move:                      setCursor(Qt::SizeAllCursor); return;
                default: break;
                }
            }
        }
        setCursor(Qt::ArrowCursor);
        return;
    }

    if (m_selectedIndex < 0 || m_selectedIndex >= m_scene->sources.size()) return;
    SourceItem &src = m_scene->sources[m_selectedIndex];
    if (src.locked) return;

    QPointF delta = cPt - m_dragStartCanvas;
    QRectF r = m_dragOrigRect;
    const double minSize = 40.0;
    const double snapDist = 18.0;

    if (m_activeHandle == Move) {
        r.translate(delta);
        if (m_snapToEdges) {
            if (qAbs(r.left()) < snapDist) r.moveLeft(0);
            if (qAbs(r.top()) < snapDist) r.moveTop(0);
            if (qAbs(r.right() - m_canvasW) < snapDist) r.moveRight(m_canvasW);
            if (qAbs(r.bottom() - m_canvasH) < snapDist) r.moveBottom(m_canvasH);
            if (qAbs(r.center().x() - m_canvasW * 0.5) < snapDist)
                r.moveCenter(QPointF(m_canvasW * 0.5, r.center().y()));
            if (qAbs(r.center().y() - m_canvasH * 0.5) < snapDist)
                r.moveCenter(QPointF(r.center().x(), m_canvasH * 0.5));
        }
    } else {
        if (m_activeHandle == TopLeft || m_activeHandle == Left || m_activeHandle == BottomLeft) {
            double nl = qMin(r.right() - minSize, r.left() + delta.x());
            r.setLeft(nl);
        }
        if (m_activeHandle == TopRight || m_activeHandle == Right || m_activeHandle == BottomRight) {
            double nr = qMax(r.left() + minSize, r.right() + delta.x());
            r.setRight(nr);
        }
        if (m_activeHandle == TopLeft || m_activeHandle == Top || m_activeHandle == TopRight) {
            double nt = qMin(r.bottom() - minSize, r.top() + delta.y());
            r.setTop(nt);
        }
        if (m_activeHandle == BottomLeft || m_activeHandle == Bottom || m_activeHandle == BottomRight) {
            double nb = qMax(r.top() + minSize, r.bottom() + delta.y());
            r.setBottom(nb);
        }
    }

    src.rect = r;
    emit sourceModified();
    update();
}

void CanvasWidget::mouseReleaseEvent(QMouseEvent *) {
    m_activeHandle = None;
}

void CanvasWidget::mouseDoubleClickEvent(QMouseEvent *event) {
    if (!m_interactive || !m_scene) return;
    int hit = hitTestSource(widgetToCanvas(mouseEventPos(event)));
    if (hit >= 0) {
        m_selectedIndex = hit;
        emit sourceSelected(hit);
        emit propertiesRequested(hit);
    }
}

void CanvasWidget::contextMenuEvent(QContextMenuEvent *event) {
    if (!m_interactive || !m_scene) return;
    int hit = hitTestSource(widgetToCanvas(event->pos()));
    if (hit >= 0) {
        m_selectedIndex = hit;
        emit sourceSelected(hit);
    }
    if (m_selectedIndex < 0) return;

    QMenu menu(this);
    QAction *propAct   = menu.addAction("Özellikler...");
    menu.addSeparator();
    QAction *fitAct    = menu.addAction("Ekrana Sığdır (Ctrl+F)");
    QAction *centerAct = menu.addAction("Tuvalde Ortala (Ctrl+D)");
    menu.addSeparator();
    QAction *upAct     = menu.addAction("Yukarı Taşı");
    QAction *downAct   = menu.addAction("Aşağı Taşı");
    menu.addSeparator();
    QAction *lockAct   = menu.addAction("Kilidi Değiştir");
    QAction *visAct    = menu.addAction("Gizle / Göster");
    menu.addSeparator();
    QAction *delAct    = menu.addAction("Kaynağı Sil");

    QAction *chosen = menu.exec(event->globalPos());
    if (!chosen) return;

    if (chosen == propAct)        emit contextActionRequested("properties", m_selectedIndex);
    else if (chosen == fitAct)    emit contextActionRequested("fit", m_selectedIndex);
    else if (chosen == centerAct) emit contextActionRequested("center", m_selectedIndex);
    else if (chosen == upAct)     emit contextActionRequested("up", m_selectedIndex);
    else if (chosen == downAct)   emit contextActionRequested("down", m_selectedIndex);
    else if (chosen == lockAct)   emit contextActionRequested("lock", m_selectedIndex);
    else if (chosen == visAct)    emit contextActionRequested("visibility", m_selectedIndex);
    else if (chosen == delAct)    emit contextActionRequested("delete", m_selectedIndex);
}

// ============================================================================
// VuMeterWidget & AudioChannelStrip UYGULAMASI
// ============================================================================

VuMeterWidget::VuMeterWidget(QWidget *parent) : QWidget(parent) {
    setFixedHeight(26);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void VuMeterWidget::setLevels(double left, double right, double peakL, double peakR, bool muted) {
    m_left = qBound(0.0, left, 1.0);
    m_right = qBound(0.0, right, 1.0);
    m_peakL = qBound(0.0, peakL, 1.0);
    m_peakR = qBound(0.0, peakR, 1.0);
    m_muted = muted;
    update();
}

void VuMeterWidget::paintEvent(QPaintEvent *) {
    QPainter p(this);
    const int w = width();
    const int barH = 6;

    auto drawBar = [&](int y, double level, double peak) {
        p.fillRect(0, y, w, barH, QColor(28, 30, 38));

        if (!m_muted && level > 0.001) {
            int filledW = static_cast<int>(w * level);
            int gEnd = static_cast<int>(w * 0.66);
            int yEnd = static_cast<int>(w * 0.85);

            // Yeşil bölge (-60..-20 dB)
            int gw = qMin(filledW, gEnd);
            if (gw > 0) p.fillRect(0, y, gw, barH, QColor(46, 204, 113));

            // Sarı bölge (-20..-9 dB)
            if (filledW > gEnd) {
                int yw = qMin(filledW, yEnd) - gEnd;
                p.fillRect(gEnd, y, yw, barH, QColor(241, 196, 15));
            }

            // Kırmızı bölge (-9..0 dB)
            if (filledW > yEnd) {
                int rw = filledW - yEnd;
                p.fillRect(yEnd, y, rw, barH, QColor(231, 76, 60));
            }
        }

        // Peak-Hold çizgisi
        if (!m_muted && peak > 0.02) {
            int px = qBound(0, static_cast<int>(w * peak), w - 2);
            QColor pc = (peak > 0.85) ? QColor(255, 80, 80)
                        : (peak > 0.66) ? QColor(255, 220, 80)
                                        : QColor(120, 255, 160);
            p.fillRect(px, y, 2, barH, pc);
        }
    };

    drawBar(1, m_left, m_peakL);
    drawBar(9, m_right, m_peakR);

    // dB cetveli
    p.setPen(QColor(130, 138, 155));
    p.setFont(QFont("Consolas", 7));
    const QVector<QPair<double, QString>> ticks = {
        {0.0, "-60"}, {0.33, "-40"}, {0.66, "-20"}, {0.85, "-9"}, {0.96, "0"}
    };
    for (const auto &t : ticks) {
        int tx = static_cast<int>(w * t.first);
        p.drawText(tx, 24, t.second);
    }
}

AudioChannelStrip::AudioChannelStrip(const AudioChannel &channel, int index, QWidget *parent)
    : QWidget(parent), m_index(index) {
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(6, 4, 6, 6);
    root->setSpacing(3);

    auto *topRow = new QHBoxLayout();
    m_nameLabel = new QLabel(channel.name, this);
    m_nameLabel->setStyleSheet("font-weight: 600; color: #e2e6f0;");
    m_dbLabel = new QLabel("0.0 dB", this);
    m_dbLabel->setStyleSheet("color: #9ba3b5; font-family: Consolas; font-size: 11px;");
    topRow->addWidget(m_nameLabel);
    topRow->addStretch();
    topRow->addWidget(m_dbLabel);
    root->addLayout(topRow);

    m_meter = new VuMeterWidget(this);
    root->addWidget(m_meter);

    auto *ctrlRow = new QHBoxLayout();
    m_slider = new QSlider(Qt::Horizontal, this);
    m_slider->setRange(0, 100);
    m_slider->setValue(channel.volume);

    m_muteBtn = new QPushButton(channel.muted ? "Sessiz" : "Açık", this);
    m_muteBtn->setCheckable(true);
    m_muteBtn->setChecked(channel.muted);
    m_muteBtn->setFixedWidth(58);

    m_filterBtn = new QPushButton("Filtre", this);
    m_filterBtn->setFixedWidth(52);

    ctrlRow->addWidget(m_slider, 1);
    ctrlRow->addWidget(m_muteBtn);
    ctrlRow->addWidget(m_filterBtn);
    root->addLayout(ctrlRow);

    syncControls(channel);

    connect(m_slider, &QSlider::valueChanged, this, [this](int val) {
        emit volumeChanged(m_index, val);
    });
    connect(m_muteBtn, &QPushButton::toggled, this, [this](bool checked) {
        m_muteBtn->setText(checked ? "Sessiz" : "Açık");
        emit muteToggled(m_index, checked);
    });
    connect(m_filterBtn, &QPushButton::clicked, this, [this]() {
        emit filterClicked(m_index);
    });
}

void AudioChannelStrip::updateMeter(double left, double right, double peakL, double peakR, bool muted) {
    m_meter->setLevels(left, right, peakL, peakR, muted);
}

void AudioChannelStrip::syncControls(const AudioChannel &channel) {
    m_nameLabel->setText(channel.name);
    if (channel.muted || channel.volume == 0) {
        m_dbLabel->setText("-inf dB");
    } else {
        double db = 20.0 * std::log10(channel.volume / 100.0);
        m_dbLabel->setText(QString::number(db, 'f', 1) + " dB");
    }
    m_muteBtn->setStyleSheet(channel.muted
                                 ? "background-color: #a93226; color: white; font-weight: bold;"
                                 : "");
}

// ============================================================================
// SourcePropertiesDialog UYGULAMASI
// ============================================================================

SourcePropertiesDialog::SourcePropertiesDialog(SourceItem &item, int canvasW, int canvasH, QWidget *parent)
    : QDialog(parent), m_item(item),
    m_chosenFont(item.font), m_chosenColor(item.color), m_chosenBgColor(item.bgColor) {
    setWindowTitle("Kaynak Özellikleri - " + item.name);
    setMinimumWidth(460);

    auto *mainLay = new QVBoxLayout(this);
    auto *form = new QFormLayout();

    m_nameEdit = new QLineEdit(item.name, this);
    form->addRow("Kaynak Adı:", m_nameEdit);

    // Türe Özel Ayarlar
    if (item.type == SourceType::DisplayCapture) {
        m_screenCombo = new QComboBox(this);
        const auto screens = QGuiApplication::screens();
        for (int i = 0; i < screens.size(); ++i) {
            QSize sz = screens[i]->size();
            m_screenCombo->addItem(QString("Ekran %1 (%2 - %3x%4)")
                                       .arg(i + 1).arg(screens[i]->name())
                                       .arg(sz.width()).arg(sz.height()), i);
        }
        m_screenCombo->setCurrentIndex(qBound(0, item.screenIndex, qMax(0, m_screenCombo->count() - 1)));
        form->addRow("Yakalama Monitörü:", m_screenCombo);
    }
    else if (item.type == SourceType::TextOverlay || item.type == SourceType::ClockOverlay) {
        if (item.type == SourceType::TextOverlay) {
            m_textEdit = new QLineEdit(item.textContent, this);
            form->addRow("Metin İçeriği:", m_textEdit);
        } else {
            m_clockFormatEdit = new QLineEdit(item.clockFormat, this);
            m_clockFormatEdit->setPlaceholderText("HH:mm:ss | dd.MM.yyyy");
            form->addRow("Saat Biçimi:", m_clockFormatEdit);
        }

        m_fontBtn = new QPushButton(QString("%1 (%2 pt)").arg(m_chosenFont.family()).arg(m_chosenFont.pointSize()), this);
        connect(m_fontBtn, &QPushButton::clicked, this, [this]() {
            bool ok = false;
            QFont f = QFontDialog::getFont(&ok, m_chosenFont, this, "Yazı Tipi Seç");
            if (ok) {
                m_chosenFont = f;
                m_fontBtn->setText(QString("%1 (%2 pt)").arg(f.family()).arg(f.pointSize()));
            }
        });
        form->addRow("Yazı Tipi:", m_fontBtn);

        m_colorBtn = new QPushButton("Metin Rengini Seç", this);
        m_colorBtn->setStyleSheet(QString("background-color: %1; color: #000;").arg(m_chosenColor.name()));
        connect(m_colorBtn, &QPushButton::clicked, this, [this]() {
            QColor c = QColorDialog::getColor(m_chosenColor, this, "Metin Rengi");
            if (c.isValid()) {
                m_chosenColor = c;
                m_colorBtn->setStyleSheet(QString("background-color: %1;").arg(c.name()));
            }
        });
        form->addRow("Metin Rengi:", m_colorBtn);

        m_bgColorBtn = new QPushButton("Arka Plan Rengini Seç (Şeffaflık Destekli)", this);
        connect(m_bgColorBtn, &QPushButton::clicked, this, [this]() {
            QColor c = QColorDialog::getColor(m_chosenBgColor, this, "Arka Plan Rengi", QColorDialog::ShowAlphaChannel);
            if (c.isValid()) m_chosenBgColor = c;
        });
        form->addRow("Arka Plan Kutusu:", m_bgColorBtn);
    }
    else if (item.type == SourceType::ImageSource) {
        auto *row = new QHBoxLayout();
        m_imagePathEdit = new QLineEdit(item.imagePath, this);
        auto *browseBtn = new QPushButton("Gözat...", this);
        connect(browseBtn, &QPushButton::clicked, this, [this]() {
            QString f = QFileDialog::getOpenFileName(this, "Görsel Seç", "", "Görseller (*.png *.jpg *.jpeg *.bmp *.webp)");
            if (!f.isEmpty()) m_imagePathEdit->setText(f);
        });
        row->addWidget(m_imagePathEdit, 1);
        row->addWidget(browseBtn);
        form->addRow("Görsel Dosyası:", row);
    }
    else if (item.type == SourceType::ColorSource) {
        m_colorBtn = new QPushButton("Renk Seç (" + m_chosenColor.name() + ")", this);
        m_colorBtn->setStyleSheet(QString("background-color: %1;").arg(m_chosenColor.name()));
        connect(m_colorBtn, &QPushButton::clicked, this, [this]() {
            QColor c = QColorDialog::getColor(m_chosenColor, this, "Kaynak Rengi");
            if (c.isValid()) {
                m_chosenColor = c;
                m_colorBtn->setText("Renk Seç (" + c.name() + ")");
                m_colorBtn->setStyleSheet(QString("background-color: %1;").arg(c.name()));
            }
        });
        form->addRow("Dolgu Rengi:", m_colorBtn);
    }

    mainLay->addLayout(form);

    // Dönüştürme & Filtreler Grubu
    auto *transGroup = new QGroupBox("Dönüştürme ve Filtreler", this);
    auto *tForm = new QFormLayout(transGroup);

    auto *posRow = new QHBoxLayout();
    m_xSpin = new QDoubleSpinBox(this); m_xSpin->setRange(-canvasW, canvasW * 2); m_xSpin->setValue(item.rect.x());
    m_ySpin = new QDoubleSpinBox(this); m_ySpin->setRange(-canvasH, canvasH * 2); m_ySpin->setValue(item.rect.y());
    posRow->addWidget(new QLabel("X:", this)); posRow->addWidget(m_xSpin);
    posRow->addWidget(new QLabel("Y:", this)); posRow->addWidget(m_ySpin);
    tForm->addRow("Konum:", posRow);

    auto *sizeRow = new QHBoxLayout();
    m_wSpin = new QDoubleSpinBox(this); m_wSpin->setRange(20, canvasW * 3); m_wSpin->setValue(item.rect.width());
    m_hSpin = new QDoubleSpinBox(this); m_hSpin->setRange(20, canvasH * 3); m_hSpin->setValue(item.rect.height());
    sizeRow->addWidget(new QLabel("G:", this)); sizeRow->addWidget(m_wSpin);
    sizeRow->addWidget(new QLabel("Y:", this)); sizeRow->addWidget(m_hSpin);
    tForm->addRow("Boyut:", sizeRow);

    auto *opRow = new QHBoxLayout();
    m_opacitySlider = new QSlider(Qt::Horizontal, this);
    m_opacitySlider->setRange(0, 100);
    m_opacitySlider->setValue(static_cast<int>(item.opacity * 100));
    m_opacityValLabel = new QLabel(QString("%1%").arg(m_opacitySlider->value()), this);
    connect(m_opacitySlider, &QSlider::valueChanged, this, [this](int v) {
        m_opacityValLabel->setText(QString("%1%").arg(v));
    });
    opRow->addWidget(m_opacitySlider, 1);
    opRow->addWidget(m_opacityValLabel);
    tForm->addRow("Opaklık:", opRow);

    m_rotSpin = new QDoubleSpinBox(this);
    m_rotSpin->setRange(-360.0, 360.0);
    m_rotSpin->setSuffix("°");
    m_rotSpin->setValue(item.rotation);
    tForm->addRow("Döndürme:", m_rotSpin);

    m_brightSpin = new QDoubleSpinBox(this);
    m_brightSpin->setRange(-1.0, 1.0);
    m_brightSpin->setSingleStep(0.05);
    m_brightSpin->setValue(item.brightness);
    tForm->addRow("Parlaklık Filtresi:", m_brightSpin);

    m_lockCheck = new QCheckBox("Tuvalde Konumu Kilitle", this);
    m_lockCheck->setChecked(item.locked);
    tForm->addRow(m_lockCheck);

    mainLay->addWidget(transGroup);

    auto *btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(btns, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, this, &QDialog::reject);
    mainLay->addWidget(btns);
}

void SourcePropertiesDialog::applyToItem() {
    if (!m_nameEdit->text().trimmed().isEmpty())
        m_item.name = m_nameEdit->text().trimmed();

    m_item.rect = QRectF(m_xSpin->value(), m_ySpin->value(), m_wSpin->value(), m_hSpin->value());
    m_item.opacity = m_opacitySlider->value() / 100.0;
    m_item.rotation = m_rotSpin->value();
    m_item.brightness = m_brightSpin->value();
    m_item.locked = m_lockCheck->isChecked();

    if (m_screenCombo) m_item.screenIndex = m_screenCombo->currentData().toInt();
    if (m_textEdit) m_item.textContent = m_textEdit->text();
    if (m_clockFormatEdit) m_item.clockFormat = m_clockFormatEdit->text();
    if (m_fontBtn) m_item.font = m_chosenFont;
    if (m_colorBtn) m_item.color = m_chosenColor;
    if (m_bgColorBtn) m_item.bgColor = m_chosenBgColor;
    if (m_imagePathEdit) {
        m_item.imagePath = m_imagePathEdit->text();
        m_item.cachedPixmap = QPixmap(m_item.imagePath);
    }
}

// ============================================================================
// SettingsDialog UYGULAMASI
// ============================================================================

SettingsDialog::SettingsDialog(AppSettings &settings, QWidget *parent)
    : QDialog(parent), m_settings(settings) {
    setWindowTitle("Ayarlar - MiniOBS Studio");
    resize(700, 460);

    auto *root = new QVBoxLayout(this);
    auto *body = new QHBoxLayout();

    m_navList = new QListWidget(this);
    m_navList->setFixedWidth(160);
    m_navList->addItems({"Genel", "Yayın", "Çıkış", "Video", "Kısayollar"});

    m_pages = new QStackedWidget(this);

    // 1. Genel
    auto *genPage = new QWidget(this);
    auto *genForm = new QFormLayout(genPage);
    m_gridCheck = new QCheckBox("Tuvalde hizalama ızgarasını göster", this);
    m_gridCheck->setChecked(settings.showGrid);
    m_snapCheck = new QCheckBox("Kaynakları tuval kenarlarına ve merkeze yapıştır", this);
    m_snapCheck->setChecked(settings.snapToEdges);
    m_exitConfirmCheck = new QCheckBox("Aktif yayın/kayıt varken çıkışta onay sor", this);
    m_exitConfirmCheck->setChecked(settings.confirmOnExit);
    genForm->addRow(m_gridCheck);
    genForm->addRow(m_snapCheck);
    genForm->addRow(m_exitConfirmCheck);
    m_pages->addWidget(genPage);

    // 2. Yayın
    auto *strPage = new QWidget(this);
    auto *strForm = new QFormLayout(strPage);
    m_serviceCombo = new QComboBox(this);
    m_serviceCombo->addItems({"Twitch", "YouTube - RTMPS", "Kick", "Özel RTMP Sunucusu"});
    m_serviceCombo->setCurrentText(settings.streamService);
    m_rtmpEdit = new QLineEdit(settings.rtmpUrl, this);
    auto *keyRow = new QHBoxLayout();
    m_keyEdit = new QLineEdit(settings.streamKey, this);
    m_keyEdit->setEchoMode(QLineEdit::Password);
    auto *showKeyBtn = new QPushButton("Göster", this);
    showKeyBtn->setCheckable(true);
    connect(showKeyBtn, &QPushButton::toggled, this, [this](bool show) {
        m_keyEdit->setEchoMode(show ? QLineEdit::Normal : QLineEdit::Password);
    });
    keyRow->addWidget(m_keyEdit, 1);
    keyRow->addWidget(showKeyBtn);
    connect(m_serviceCombo, &QComboBox::currentTextChanged, this, [this](const QString &srv) {
        if (srv == "Twitch") m_rtmpEdit->setText("rtmp://live.twitch.tv/app/");
        else if (srv == "YouTube - RTMPS") m_rtmpEdit->setText("rtmp://a.rtmp.youtube.com/live2/");
        else if (srv == "Kick") m_rtmpEdit->setText("rtmps://fa723fc1b171.global-contribute.live-video.net/app/");
    });
    strForm->addRow("Yayın Servisi:", m_serviceCombo);
    strForm->addRow("Sunucu Adresi:", m_rtmpEdit);
    strForm->addRow("Yayın Anahtarı:", keyRow);
    m_pages->addWidget(strPage);

    // 3. Çıkış
    auto *outPage = new QWidget(this);
    auto *outForm = new QFormLayout(outPage);
    auto *pathRow = new QHBoxLayout();
    m_recPathEdit = new QLineEdit(settings.recordingPath, this);
    auto *browseDirBtn = new QPushButton("Klasör Seç", this);
    connect(browseDirBtn, &QPushButton::clicked, this, [this]() {
        QString dir = QFileDialog::getExistingDirectory(this, "Kayıt Klasörü Seç", m_recPathEdit->text());
        if (!dir.isEmpty()) m_recPathEdit->setText(dir);
    });
    pathRow->addWidget(m_recPathEdit, 1);
    pathRow->addWidget(browseDirBtn);

    m_formatCombo = new QComboBox(this);
    m_formatCombo->addItems({"mp4", "mkv", "flv"});
    m_formatCombo->setCurrentText(settings.recordingFormat);

    m_bitrateCombo = new QComboBox(this);
    m_bitrateCombo->addItems({"2500k", "4500k", "6000k", "8000k", "12000k"});
    m_bitrateCombo->setCurrentText(settings.videoBitrate);

    m_encoderCombo = new QComboBox(this);
    m_encoderCombo->addItems({"libx264", "libx265", "h264_nvenc", "h264_vaapi"});
    m_encoderCombo->setCurrentText(settings.encoder);

    outForm->addRow("Kayıt Yolu:", pathRow);
    outForm->addRow("Kayıt Biçimi:", m_formatCombo);
    outForm->addRow("Video Bit Hızı:", m_bitrateCombo);
    outForm->addRow("Video Kodlayıcı (FFmpeg):", m_encoderCombo);
    m_pages->addWidget(outPage);

    // 4. Video
    auto *vidPage = new QWidget(this);
    auto *vidForm = new QFormLayout(vidPage);
    m_resCombo = new QComboBox(this);
    m_resCombo->addItems({"1920x1080", "1280x720", "2560x1440", "1600x900"});
    m_resCombo->setCurrentText(QString("%1x%2").arg(settings.canvasWidth).arg(settings.canvasHeight));

    m_fpsCombo = new QComboBox(this);
    m_fpsCombo->addItems({"15", "24", "30", "60"});
    m_fpsCombo->setCurrentText(QString::number(settings.fps));

    vidForm->addRow("Temel (Tuval) Çözünürlüğü:", m_resCombo);
    vidForm->addRow("Ortak FPS Değeri:", m_fpsCombo);
    m_pages->addWidget(vidPage);

    // 5. Kısayollar
    auto *hotPage = new QWidget(this);
    auto *hotLay = new QVBoxLayout(hotPage);
    auto *hotInfo = new QLabel(
        "<b>Aktif Uygulama Kısayolları:</b><br><br>"
        "• <b>Ctrl + F</b> : Seçili kaynağı ekrana sığdır<br>"
        "• <b>Ctrl + D</b> : Seçili kaynağı tuvalde ortala<br>"
        "• <b>Ctrl + S</b> : Sahne koleksiyonunu JSON olarak kaydet<br>"
        "• <b>F9</b> : Kaydı Başlat / Durdur<br>"
        "• <b>F10</b> : Yayını Başlat / Durdur<br>"
        "• <b>Space (Stüdyo Modu)</b> : Önizlemeden Programa Geçiş<br>"
        "• <b>Çift Tık (Tuval/Liste)</b> : Kaynak Özellikleri", this);
    hotInfo->setWordWrap(true);
    hotLay->addWidget(hotInfo);
    hotLay->addStretch();
    m_pages->addWidget(hotPage);

    connect(m_navList, &QListWidget::currentRowChanged, m_pages, &QStackedWidget::setCurrentIndex);
    m_navList->setCurrentRow(0);

    body->addWidget(m_navList);
    body->addWidget(m_pages, 1);
    root->addLayout(body, 1);

    auto *btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(btns, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(btns);
}

void SettingsDialog::applyToSettings() {
    m_settings.showGrid = m_gridCheck->isChecked();
    m_settings.snapToEdges = m_snapCheck->isChecked();
    m_settings.confirmOnExit = m_exitConfirmCheck->isChecked();

    m_settings.streamService = m_serviceCombo->currentText();
    m_settings.rtmpUrl = m_rtmpEdit->text().trimmed();
    m_settings.streamKey = m_keyEdit->text().trimmed();

    m_settings.recordingPath = m_recPathEdit->text().trimmed();
    m_settings.recordingFormat = m_formatCombo->currentText();
    m_settings.videoBitrate = m_bitrateCombo->currentText();
    m_settings.encoder = m_encoderCombo->currentText();

    QStringList dims = m_resCombo->currentText().split('x');
    if (dims.size() == 2) {
        m_settings.canvasWidth = dims[0].toInt();
        m_settings.canvasHeight = dims[1].toInt();
    }
    m_settings.fps = m_fpsCombo->currentText().toInt();
}

// ============================================================================
// MainWindow UYGULAMASI
// ============================================================================

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    setWindowTitle("MiniOBS Studio 1.0 - Saf Qt Mimarisi");
    resize(1380, 860);
    setDockNestingEnabled(true);

    m_settings.recordingPath = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    if (m_settings.recordingPath.isEmpty()) m_settings.recordingPath = QDir::homePath();

    applyObsDarkTheme();
    setupMenus();
    setupCentralViewports();
    setupDocks();
    setupStatusBar();

    // Kayıtlı yapılandırma varsa yükle, yoksa varsayılan profesyonel sahneleri kur
    if (!loadJsonFromFile(defaultConfigPath())) {
        populateDefaultSetup();
    }

    refreshSceneList();
    refreshSourceList();
    rebuildAudioMixer();
    bindCanvasesToScenes();

    // Render ve Durum Zamanlayıcıları
    m_fpsClock.start();
    m_renderTimer = new QTimer(this);
    connect(m_renderTimer, &QTimer::timeout, this, &MainWindow::onFrameTick);
    m_renderTimer->start(1000 / qMax(1, m_settings.fps));

    m_statusTimer = new QTimer(this);
    connect(m_statusTimer, &QTimer::timeout, this, &MainWindow::onStatusTimerTick);
    m_statusTimer->start(1000);

    appendLog("INFO", "MiniOBS Studio başlatıldı. Tuval: "
                          + QString("%1x%2 @ %3 FPS").arg(m_settings.canvasWidth).arg(m_settings.canvasHeight).arg(m_settings.fps));
}

MainWindow::~MainWindow() {
    stopFfmpegProcess(m_recordProcess, "Kayıt");
    stopFfmpegProcess(m_streamProcess, "Yayın");
}

void MainWindow::closeEvent(QCloseEvent *event) {
    if (m_settings.confirmOnExit && (m_isRecording || m_isStreaming)) {
        auto reply = QMessageBox::question(
            this, "Aktif Çıkış Var",
            "Şu anda aktif bir yayın veya kayıt devam ediyor. Kapatmak istediğine emin misin?",
            QMessageBox::Yes | QMessageBox::No);
        if (reply != QMessageBox::Yes) {
            event->ignore();
            return;
        }
    }
    stopFfmpegProcess(m_recordProcess, "Kayıt");
    stopFfmpegProcess(m_streamProcess, "Yayın");
    saveJsonToFile(defaultConfigPath());
    event->accept();
}

void MainWindow::applyObsDarkTheme() {
    setStyleSheet(R"(
        QMainWindow, QDialog {
            background-color: #1d1f26;
            color: #e4e7f0;
        }
        QMenuBar {
            background-color: #252832;
            color: #e4e7f0;
            border-bottom: 1px solid #353947;
        }
        QMenuBar::item:selected { background-color: #3c6df0; }
        QMenu {
            background-color: #252832;
            color: #e4e7f0;
            border: 1px solid #3c4152;
        }
        QMenu::item:selected { background-color: #3c6df0; }
        QDockWidget {
            color: #d6dae6;
            font-weight: 600;
            titlebar-close-icon: none;
        }
        QDockWidget::title {
            background-color: #282c37;
            padding: 6px 10px;
            border-bottom: 1px solid #383d4d;
        }
        QListWidget, QPlainTextEdit, QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox {
            background-color: #181a20;
            color: #e4e7f0;
            border: 1px solid #353a4a;
            border-radius: 4px;
            padding: 3px;
        }
        QListWidget::item {
            padding: 5px 8px;
            border-radius: 3px;
        }
        QListWidget::item:selected {
            background-color: #3c6df0;
            color: #ffffff;
        }
        QListWidget::item:hover:!selected {
            background-color: #2c3140;
        }
        QPushButton {
            background-color: #2f3442;
            color: #e4e7f0;
            border: 1px solid #41475a;
            border-radius: 4px;
            padding: 6px 10px;
            font-weight: 500;
        }
        QPushButton:hover { background-color: #3b4154; }
        QPushButton:pressed { background-color: #252936; }
        QPushButton:checked {
            background-color: #3c6df0;
            border-color: #5b86ff;
            color: white;
        }
        QPushButton:disabled {
            background-color: #232630;
            color: #697082;
        }
        QSlider::groove:horizontal {
            height: 5px;
            background: #353a4a;
            border-radius: 2px;
        }
        QSlider::sub-page:horizontal {
            background: #3c6df0;
            border-radius: 2px;
        }
        QSlider::handle:horizontal {
            background: #e4e7f0;
            width: 12px;
            margin: -4px 0;
            border-radius: 6px;
        }
        QGroupBox {
            border: 1px solid #363b4b;
            border-radius: 5px;
            margin-top: 10px;
            padding-top: 10px;
            font-weight: 600;
        }
        QStatusBar {
            background-color: #252832;
            color: #c8cedd;
            border-top: 1px solid #353947;
        }
        QScrollArea {
            border: none;
            background-color: #1f222a;
        }
    )");
}

void MainWindow::setupMenus() {
    auto *fileMenu = menuBar()->addMenu("Dosya");
    fileMenu->addAction("Kayıtları Göster", this, &MainWindow::onOpenRecordingsFolder);
    fileMenu->addSeparator();
    auto *saveAct = fileMenu->addAction("Sahne Koleksiyonunu Kaydet...", this, &MainWindow::onSaveCollection);
    saveAct->setShortcut(QKeySequence::Save);
    fileMenu->addAction("Sahne Koleksiyonunu Yükle...", this, &MainWindow::onLoadCollection);
    fileMenu->addSeparator();
    fileMenu->addAction("Ayarlar", this, &MainWindow::onOpenSettings);
    fileMenu->addSeparator();
    fileMenu->addAction("Çıkış", this, &QWidget::close);

    auto *editMenu = menuBar()->addMenu("Düzenle");
    auto *fitAct = editMenu->addAction("Kaynağı Ekrana Sığdır", this, [this]() { fitSourceToCanvas(m_selectedSourceIdx); });
    fitAct->setShortcut(QKeySequence("Ctrl+F"));
    auto *ctrAct = editMenu->addAction("Kaynağı Tuvalde Ortala", this, [this]() { centerSourceOnCanvas(m_selectedSourceIdx); });
    ctrAct->setShortcut(QKeySequence("Ctrl+D"));
    editMenu->addSeparator();
    auto *gridAct = editMenu->addAction("Hizalama Izgarasını Göster");
    gridAct->setCheckable(true);
    gridAct->setChecked(m_settings.showGrid);
    connect(gridAct, &QAction::toggled, this, [this](bool on) {
        m_settings.showGrid = on;
        m_previewCanvas->setShowGrid(on);
    });

    auto *viewMenu = menuBar()->addMenu("Görünüm");
    viewMenu->addAction("Panel Yerleşimini Sıfırla", this, &MainWindow::onResetLayout);

    auto *colMenu = menuBar()->addMenu("Sahne Koleksiyonu");
    colMenu->addAction("Varsayılan Sahne Şablonunu Yükle", this, &MainWindow::onResetDefaultScenes);

    auto *toolsMenu = menuBar()->addMenu("Araçlar");
    toolsMenu->addAction("FFmpeg Durumunu Kontrol Et", this, &MainWindow::onCheckFfmpeg);
    auto *recKey = toolsMenu->addAction("Kaydı Başlat / Durdur", this, &MainWindow::onToggleRecording);
    recKey->setShortcut(QKeySequence(Qt::Key_F9));
    auto *strKey = toolsMenu->addAction("Yayını Başlat / Durdur", this, &MainWindow::onToggleStreaming);
    strKey->setShortcut(QKeySequence(Qt::Key_F10));
    QMenu *helpMenu = menuBar()->addMenu("Yardım");
    QAction *aboutAct = helpMenu->addAction("Hakkında");

    connect(aboutAct, &QAction::triggered, this, [this]() {
        QMessageBox::aboutQt(this);
    });
}

void MainWindow::setupCentralViewports() {
    auto *central = new QWidget(this);
    auto *lay = new QVBoxLayout(central);
    lay->setContentsMargins(4, 4, 4, 4);

    m_viewportSplitter = new QSplitter(Qt::Horizontal, central);

    m_previewCanvas = new CanvasWidget(true, m_viewportSplitter);
    connect(m_previewCanvas, &CanvasWidget::sourceSelected, this, &MainWindow::onSourceSelectedFromCanvas);
    connect(m_previewCanvas, &CanvasWidget::propertiesRequested, this, [this](int idx) {
        m_selectedSourceIdx = idx;
        onEditSourceProperties();
    });
    connect(m_previewCanvas, &CanvasWidget::contextActionRequested, this, &MainWindow::onCanvasContextAction);

    // Stüdyo Modu Orta Geçiş Sütunu
    m_studioCenterPanel = new QWidget(m_viewportSplitter);
    m_studioCenterPanel->setFixedWidth(120);
    auto *midLay = new QVBoxLayout(m_studioCenterPanel);
    midLay->addStretch();
    m_studioTransitionBtn = new QPushButton("Geçiş Yap >>", m_studioCenterPanel);
    m_studioTransitionBtn->setMinimumHeight(42);
    m_studioTransitionBtn->setStyleSheet("background-color: #3c6df0; color: white; font-weight: bold;");
    connect(m_studioTransitionBtn, &QPushButton::clicked, this, &MainWindow::onTriggerTransition);
    auto *quickCutBtn = new QPushButton("Hızlı Kes", m_studioCenterPanel);
    connect(quickCutBtn, &QPushButton::clicked, this, [this]() {
        m_transitionCombo->setCurrentIndex(0);
        onTriggerTransition();
    });
    auto *quickFadeBtn = new QPushButton("Solma (Fade)", m_studioCenterPanel);
    connect(quickFadeBtn, &QPushButton::clicked, this, [this]() {
        m_transitionCombo->setCurrentIndex(1);
        onTriggerTransition();
    });
    midLay->addWidget(m_studioTransitionBtn);
    midLay->addSpacing(8);
    midLay->addWidget(quickCutBtn);
    midLay->addWidget(quickFadeBtn);
    midLay->addStretch();
    m_studioCenterPanel->setVisible(false);

    // Program (Canlı Çıkış) Tuvali - sadece Stüdyo Modunda görünür
    m_programCanvas = new CanvasWidget(false, m_viewportSplitter);
    m_programCanvas->setBadge("PROGRAM (CANLI)", QColor(200, 45, 45, 220));
    m_programCanvas->setVisible(false);

    m_viewportSplitter->addWidget(m_previewCanvas);
    m_viewportSplitter->addWidget(m_studioCenterPanel);
    m_viewportSplitter->addWidget(m_programCanvas);

    lay->addWidget(m_viewportSplitter, 1);
    setCentralWidget(central);
}

void MainWindow::setupDocks() {
    auto makeToolBtn = [this](const QString &text, const QString &tip) {
        auto *b = new QPushButton(text, this);
        b->setToolTip(tip);
        b->setFixedHeight(28);
        return b;
    };

    // 1. SAHNELER DOCK
    m_scenesDock = new QDockWidget("Sahneler", this);
    m_scenesDock->setObjectName("ScenesDock");
    auto *scWidget = new QWidget(m_scenesDock);
    auto *scLay = new QVBoxLayout(scWidget);
    scLay->setContentsMargins(6, 6, 6, 6);
    m_scenesList = new QListWidget(scWidget);
    connect(m_scenesList, &QListWidget::currentRowChanged, this, &MainWindow::onSceneSelected);
    connect(m_scenesList, &QListWidget::itemDoubleClicked, this, &MainWindow::onRenameScene);
    scLay->addWidget(m_scenesList, 1);

    auto *scBar = new QHBoxLayout();
    auto *scAdd = makeToolBtn("+", "Sahne Ekle");
    auto *scDel = makeToolBtn("-", "Sahne Sil");
    auto *scDup = makeToolBtn("Kopya", "Sahneyi Çoğalt");
    auto *scUp  = makeToolBtn("▲", "Yukarı Taşı");
    auto *scDn  = makeToolBtn("▼", "Aşağı Taşı");
    connect(scAdd, &QPushButton::clicked, this, &MainWindow::onAddScene);
    connect(scDel, &QPushButton::clicked, this, &MainWindow::onRemoveScene);
    connect(scDup, &QPushButton::clicked, this, &MainWindow::onDuplicateScene);
    connect(scUp,  &QPushButton::clicked, this, &MainWindow::onMoveSceneUp);
    connect(scDn,  &QPushButton::clicked, this, &MainWindow::onMoveSceneDown);
    scBar->addWidget(scAdd); scBar->addWidget(scDel); scBar->addWidget(scDup);
    scBar->addStretch(); scBar->addWidget(scUp); scBar->addWidget(scDn);
    scLay->addLayout(scBar);
    m_scenesDock->setWidget(scWidget);

    // 2. KAYNAKLAR DOCK
    m_sourcesDock = new QDockWidget("Kaynaklar", this);
    m_sourcesDock->setObjectName("SourcesDock");
    auto *srcWidget = new QWidget(m_sourcesDock);
    auto *srcLay = new QVBoxLayout(srcWidget);
    srcLay->setContentsMargins(6, 6, 6, 6);
    m_sourcesList = new QListWidget(srcWidget);
    connect(m_sourcesList, &QListWidget::currentRowChanged, this, &MainWindow::onSourceSelectedFromList);
    connect(m_sourcesList, &QListWidget::itemDoubleClicked, this, &MainWindow::onEditSourceProperties);
    srcLay->addWidget(m_sourcesList, 1);

    auto *srcBar = new QHBoxLayout();
    auto *srcAdd  = makeToolBtn("+", "Kaynak Ekle");
    auto *srcDel  = makeToolBtn("-", "Kaynağı Sil");
    auto *srcProp = makeToolBtn("Özellik", "Özellikler");
    auto *srcVis  = makeToolBtn("Görünür", "Göster / Gizle");
    auto *srcLock = makeToolBtn("Kilit", "Kilitle / Aç");
    auto *srcUp   = makeToolBtn("▲", "Katmanı Üste Al");
    auto *srcDn   = makeToolBtn("▼", "Katmanı Alta Al");
    connect(srcAdd,  &QPushButton::clicked, this, &MainWindow::onAddSourcePopup);
    connect(srcDel,  &QPushButton::clicked, this, &MainWindow::onRemoveSource);
    connect(srcProp, &QPushButton::clicked, this, &MainWindow::onEditSourceProperties);
    connect(srcVis,  &QPushButton::clicked, this, &MainWindow::onToggleSourceVisibility);
    connect(srcLock, &QPushButton::clicked, this, &MainWindow::onToggleSourceLock);
    connect(srcUp,   &QPushButton::clicked, this, &MainWindow::onMoveSourceUp);
    connect(srcDn,   &QPushButton::clicked, this, &MainWindow::onMoveSourceDown);
    srcBar->addWidget(srcAdd); srcBar->addWidget(srcDel); srcBar->addWidget(srcProp);
    srcBar->addWidget(srcVis); srcBar->addWidget(srcLock);
    srcBar->addStretch(); srcBar->addWidget(srcUp); srcBar->addWidget(srcDn);
    srcLay->addLayout(srcBar);
    m_sourcesDock->setWidget(srcWidget);

    // 3. SES KARIŞTIRICISI DOCK
    m_mixerDock = new QDockWidget("Ses Karıştırıcısı", this);
    m_mixerDock->setObjectName("MixerDock");
    auto *mixWrapper = new QWidget(m_mixerDock);
    auto *mixWrapLay = new QVBoxLayout(mixWrapper);
    mixWrapLay->setContentsMargins(4, 4, 4, 4);

    auto *scroll = new QScrollArea(mixWrapper);
    scroll->setWidgetResizable(true);
    m_mixerContainer = new QWidget(scroll);
    m_mixerLayout = new QVBoxLayout(m_mixerContainer);
    m_mixerLayout->setContentsMargins(2, 2, 2, 2);
    m_mixerLayout->setSpacing(6);
    scroll->setWidget(m_mixerContainer);
    mixWrapLay->addWidget(scroll, 1);

    auto *addAudioBtn = makeToolBtn("+ Ses Kanalı Ekle", "Yeni ses kanalı oluştur");
    connect(addAudioBtn, &QPushButton::clicked, this, &MainWindow::onAddAudioChannel);
    mixWrapLay->addWidget(addAudioBtn);
    m_mixerDock->setWidget(mixWrapper);

    // 4. SAHNE GEÇİŞLERİ DOCK
    m_transitionsDock = new QDockWidget("Sahne Geçişleri", this);
    m_transitionsDock->setObjectName("TransitionsDock");
    auto *trWidget = new QWidget(m_transitionsDock);
    auto *trLay = new QVBoxLayout(trWidget);
    trLay->setContentsMargins(8, 8, 8, 8);
    m_transitionCombo = new QComboBox(trWidget);
    m_transitionCombo->addItem("Kesme (Cut)", static_cast<int>(TransitionType::Cut));
    m_transitionCombo->addItem("Solma (Fade)", static_cast<int>(TransitionType::Fade));
    m_transitionCombo->addItem("Kaydırma (Slide)", static_cast<int>(TransitionType::SlideLeft));
    m_transitionCombo->setCurrentIndex(1);

    auto *durRow = new QHBoxLayout();
    durRow->addWidget(new QLabel("Süre:", trWidget));
    m_transitionDurationSpin = new QSpinBox(trWidget);
    m_transitionDurationSpin->setRange(50, 3000);
    m_transitionDurationSpin->setSingleStep(50);
    m_transitionDurationSpin->setSuffix(" ms");
    m_transitionDurationSpin->setValue(350);
    durRow->addWidget(m_transitionDurationSpin, 1);

    trLay->addWidget(m_transitionCombo);
    trLay->addLayout(durRow);
    trLay->addStretch();
    m_transitionsDock->setWidget(trWidget);

    // 5. KONTROLLER DOCK
    m_controlsDock = new QDockWidget("Kontroller", this);
    m_controlsDock->setObjectName("ControlsDock");
    auto *ctWidget = new QWidget(m_controlsDock);
    auto *ctLay = new QVBoxLayout(ctWidget);
    ctLay->setContentsMargins(8, 8, 8, 8);
    ctLay->setSpacing(6);

    m_streamBtn     = new QPushButton("Yayını Başlat", ctWidget);
    m_recordBtn     = new QPushButton("Kaydı Başlat", ctWidget);
    m_pauseRecBtn   = new QPushButton("Kaydı Duraklat", ctWidget);
    m_pauseRecBtn->setEnabled(false);
    m_virtualCamBtn = new QPushButton("Sanal Kamerayı Başlat", ctWidget);
    m_studioModeBtn = new QPushButton("Stüdyo Modu", ctWidget);
    m_studioModeBtn->setCheckable(true);
    m_settingsBtn   = new QPushButton("Ayarlar", ctWidget);
    auto *exitBtn   = new QPushButton("Çıkış", ctWidget);

    connect(m_streamBtn,     &QPushButton::clicked, this, &MainWindow::onToggleStreaming);
    connect(m_recordBtn,     &QPushButton::clicked, this, &MainWindow::onToggleRecording);
    connect(m_pauseRecBtn,   &QPushButton::clicked, this, &MainWindow::onTogglePauseRecording);
    connect(m_virtualCamBtn, &QPushButton::clicked, this, &MainWindow::onToggleVirtualCam);
    connect(m_studioModeBtn, &QPushButton::toggled, this, &MainWindow::onToggleStudioMode);
    connect(m_settingsBtn,   &QPushButton::clicked, this, &MainWindow::onOpenSettings);
    connect(exitBtn,         &QPushButton::clicked, this, &QWidget::close);

    ctLay->addWidget(m_streamBtn);
    ctLay->addWidget(m_recordBtn);
    ctLay->addWidget(m_pauseRecBtn);
    ctLay->addWidget(m_virtualCamBtn);
    ctLay->addWidget(m_studioModeBtn);
    ctLay->addWidget(m_settingsBtn);
    ctLay->addWidget(exitBtn);
    ctLay->addStretch();
    m_controlsDock->setWidget(ctWidget);

    // 6. CANLI LOG DOCK (Sekmeli veya gizlenebilir)
    m_logDock = new QDockWidget("Sistem Günlüğü (Log)", this);
    m_logDock->setObjectName("LogDock");
    m_logView = new QPlainTextEdit(m_logDock);
    m_logView->setReadOnly(true);
    m_logView->setMaximumBlockCount(400);
    m_logView->setFont(QFont("Consolas", 8));
    m_logDock->setWidget(m_logView);

    // Alt alana OBS tarzı yan yana dizilim
    addDockWidget(Qt::BottomDockWidgetArea, m_scenesDock);
    splitDockWidget(m_scenesDock, m_sourcesDock, Qt::Horizontal);
    splitDockWidget(m_sourcesDock, m_mixerDock, Qt::Horizontal);
    splitDockWidget(m_mixerDock, m_transitionsDock, Qt::Horizontal);
    splitDockWidget(m_transitionsDock, m_controlsDock, Qt::Horizontal);

    // Log panelini sağa koyup başlangıçta gizle (Görünüm menüsünden açılabilir)
    addDockWidget(Qt::RightDockWidgetArea, m_logDock);
    m_logDock->setVisible(false);

    // Görünüm menüsüne tüm dock'ların aç/kapa aksiyonlarını ekle
    auto *viewMenu = menuBar()->findChildren<QMenu*>()[2];
    if (viewMenu) {
        viewMenu->addSeparator();
        viewMenu->addAction(m_scenesDock->toggleViewAction());
        viewMenu->addAction(m_sourcesDock->toggleViewAction());
        viewMenu->addAction(m_mixerDock->toggleViewAction());
        viewMenu->addAction(m_transitionsDock->toggleViewAction());
        viewMenu->addAction(m_controlsDock->toggleViewAction());
        viewMenu->addAction(m_logDock->toggleViewAction());
    }
}

void MainWindow::setupStatusBar() {
    m_liveStatusLabel = new QLabel("LIVE: 00:00:00", this);
    m_recStatusLabel  = new QLabel("REC: 00:00:00", this);
    m_dropStatusLabel = new QLabel("Atlanan Kare: 0", this);
    m_perfStatusLabel = new QLabel("Render: 0.0 ms | FPS: 0.0 / 30", this);

    for (auto *lbl : {m_liveStatusLabel, m_recStatusLabel, m_dropStatusLabel, m_perfStatusLabel}) {
        lbl->setContentsMargins(10, 0, 10, 0);
        statusBar()->addPermanentWidget(lbl);
    }
}

void MainWindow::populateDefaultSetup() {
    m_scenes.clear();

    // Sahne 1: Ana Masaüstü Yayını
    Scene s1;
    s1.name = "Ana Sahne (Masaüstü)";

    SourceItem clockSrc;
    clockSrc.id = QUuid::createUuid().toString();
    clockSrc.name = "Canlı Saat";
    clockSrc.type = SourceType::ClockOverlay;
    clockSrc.rect = QRectF(1480, 30, 400, 75);
    clockSrc.font = QFont("Consolas", 26, QFont::Bold);
    clockSrc.color = QColor(235, 240, 255);
    clockSrc.bgColor = QColor(18, 22, 32, 200);

    SourceItem camSrc;
    camSrc.id = QUuid::createUuid().toString();
    camSrc.name = "Kamera Katmanı";
    camSrc.type = SourceType::TestCamera;
    camSrc.rect = QRectF(1460, 760, 420, 280);

    SourceItem titleSrc;
    titleSrc.id = QUuid::createUuid().toString();
    titleSrc.name = "Alt Bant Başlık";
    titleSrc.type = SourceType::TextOverlay;
    titleSrc.textContent = "MiniOBS Studio - Canlı Masaüstü Yakalama";
    titleSrc.rect = QRectF(40, 960, 820, 80);
    titleSrc.font = QFont("Segoe UI", 26, QFont::Bold);
    titleSrc.color = Qt::white;
    titleSrc.bgColor = QColor(30, 60, 160, 195);

    SourceItem screenSrc;
    screenSrc.id = QUuid::createUuid().toString();
    screenSrc.name = "Ekran Yakalama 1";
    screenSrc.type = SourceType::DisplayCapture;
    screenSrc.screenIndex = 0;
    screenSrc.rect = QRectF(0, 0, m_settings.canvasWidth, m_settings.canvasHeight);

    // En üstteki kaynak index 0'da
    s1.sources = {clockSrc, titleSrc, camSrc, screenSrc};

    // Sahne 2: Yayın Başlıyor
    Scene s2;
    s2.name = "Yayın Başlıyor";
    SourceItem banner;
    banner.id = QUuid::createUuid().toString();
    banner.name = "Başlık Yazısı";
    banner.type = SourceType::TextOverlay;
    banner.textContent = "YAYIN BİRAZDAN BAŞLIYOR\nHazırlıklar Tamamlanıyor...";
    banner.rect = QRectF(360, 360, 1200, 320);
    banner.font = QFont("Segoe UI", 48, QFont::Bold);
    banner.color = Qt::white;
    banner.bgColor = QColor(15, 18, 28, 175);

    SourceItem bg;
    bg.id = QUuid::createUuid().toString();
    bg.name = "Stüdyo Arka Planı";
    bg.type = SourceType::ColorSource;
    bg.color = QColor(32, 54, 118);
    bg.rect = QRectF(0, 0, m_settings.canvasWidth, m_settings.canvasHeight);
    s2.sources = {banner, bg};

    // Sahne 3: Mola / Sohbet
    Scene s3;
    s3.name = "Mola / Sohbet";
    SourceItem brkText;
    brkText.id = QUuid::createUuid().toString();
    brkText.name = "Mola Metni";
    brkText.type = SourceType::TextOverlay;
    brkText.textContent = "KISA BİR MOLA\nHemen Dönüyorum";
    brkText.rect = QRectF(460, 400, 1000, 260);
    brkText.font = QFont("Segoe UI", 50, QFont::Bold);
    brkText.color = QColor(255, 220, 110);
    brkText.bgColor = QColor(0, 0, 0, 150);

    SourceItem brkBg;
    brkBg.id = QUuid::createUuid().toString();
    brkBg.name = "Koyu Arka Plan";
    brkBg.type = SourceType::ColorSource;
    brkBg.color = QColor(28, 32, 42);
    brkBg.rect = QRectF(0, 0, m_settings.canvasWidth, m_settings.canvasHeight);
    s3.sources = {brkText, brkBg};

    m_scenes = {s1, s2, s3};
    m_previewSceneIdx = 0;
    m_programSceneIdx = 0;

    // Varsayılan Ses Kanalları
    m_audioChannels = {
        {"Masaüstü Sesi", 85, false, false, false, 0, 0, 0, 0},
        {"Mikrofon / Aux", 95, false, true, true, 0, 0, 0, 0},
        {"Medya Kaynağı", 70, true, false, false, 0, 0, 0, 0}
    };
}

void MainWindow::refreshSceneList() {
    m_scenesList->blockSignals(true);
    m_scenesList->clear();
    for (int i = 0; i < m_scenes.size(); ++i) {
        QString label = m_scenes[i].name;
        if (m_studioMode && i == m_programSceneIdx) {
            label += "  [CANLI]";
        }
        m_scenesList->addItem(label);
    }
    m_previewSceneIdx = qBound(0, m_previewSceneIdx, qMax(0, m_scenes.size() - 1));
    m_programSceneIdx = qBound(0, m_programSceneIdx, qMax(0, m_scenes.size() - 1));
    m_scenesList->setCurrentRow(m_previewSceneIdx);
    m_scenesList->blockSignals(false);
}

void MainWindow::refreshSourceList() {
    m_sourcesList->blockSignals(true);
    m_sourcesList->clear();
    if (m_previewSceneIdx >= 0 && m_previewSceneIdx < m_scenes.size()) {
        const auto &sources = m_scenes[m_previewSceneIdx].sources;
        for (const auto &src : sources) {
            QString visTag = src.visible ? "Açık" : "Gizli";
            QString lockTag = src.locked ? " | Kilitli" : "";
            QString text = QString("%1 %2  (%3%4)")
                               .arg(sourceTypeIconTag(src.type), src.name, visTag, lockTag);
            auto *item = new QListWidgetItem(text, m_sourcesList);
            if (!src.visible) item->setForeground(QColor(120, 126, 140));
        }
        if (m_selectedSourceIdx >= sources.size()) m_selectedSourceIdx = sources.size() - 1;
        m_sourcesList->setCurrentRow(m_selectedSourceIdx);
    }
    m_sourcesList->blockSignals(false);
    m_previewCanvas->setSelectedIndex(m_selectedSourceIdx);
}

void MainWindow::rebuildAudioMixer() {
    for (auto *strip : m_mixerStrips) {
        m_mixerLayout->removeWidget(strip);
        strip->deleteLater();
    }
    m_mixerStrips.clear();

    // Alt boşluk öğelerini temizle
    while (QLayoutItem *li = m_mixerLayout->takeAt(0)) {
        delete li;
    }

    for (int i = 0; i < m_audioChannels.size(); ++i) {
        auto *strip = new AudioChannelStrip(m_audioChannels[i], i, m_mixerContainer);
        connect(strip, &AudioChannelStrip::volumeChanged, this, &MainWindow::onAudioVolumeChanged);
        connect(strip, &AudioChannelStrip::muteToggled,   this, &MainWindow::onAudioMuteToggled);
        connect(strip, &AudioChannelStrip::filterClicked, this, &MainWindow::onAudioFilterClicked);
        m_mixerLayout->addWidget(strip);
        m_mixerStrips.push_back(strip);
    }
    m_mixerLayout->addStretch();
}

void MainWindow::bindCanvasesToScenes() {
    m_previewCanvas->setCanvasSize(m_settings.canvasWidth, m_settings.canvasHeight);
    m_programCanvas->setCanvasSize(m_settings.canvasWidth, m_settings.canvasHeight);
    m_previewCanvas->setShowGrid(m_settings.showGrid);
    m_previewCanvas->setSnapToEdges(m_settings.snapToEdges);

    if (m_previewSceneIdx >= 0 && m_previewSceneIdx < m_scenes.size()) {
        m_previewCanvas->setScene(&m_scenes[m_previewSceneIdx]);
    }
    if (m_programSceneIdx >= 0 && m_programSceneIdx < m_scenes.size()) {
        m_programCanvas->setScene(&m_scenes[m_programSceneIdx]);
    }

    if (m_studioMode) {
        m_previewCanvas->setBadge("ÖNİZLEME (DÜZENLENEBİLİR)", QColor(45, 115, 225, 220));
    } else {
        m_previewCanvas->setBadge("", QColor());
    }
}

// ============================================================================
// ANA RENDER, EKRAN YAKALAMA, SES METRESİ VE FFMPEG DÖNGÜSÜ
// ============================================================================

void MainWindow::onFrameTick() {
    QElapsedTimer tickTimer;
    tickTimer.start();

    // Yalnızca aktif sahnelerde görünür Ekran Yakalama varsa monitör görüntüsü al (CPU optimizasyonu)
    const auto screens = QGuiApplication::screens();
    QVector<bool> neededScreens(screens.size(), false);

    auto markNeeded = [&](int sceneIdx) {
        if (sceneIdx < 0 || sceneIdx >= m_scenes.size()) return;
        for (const auto &src : m_scenes[sceneIdx].sources) {
            if (src.visible && src.type == SourceType::DisplayCapture
                && src.screenIndex >= 0 && src.screenIndex < neededScreens.size()) {
                neededScreens[src.screenIndex] = true;
            }
        }
    };
    markNeeded(m_previewSceneIdx);
    if (m_studioMode || m_isRecording || m_isStreaming) markNeeded(m_programSceneIdx);

    QVector<QPixmap> frames(screens.size());
    for (int i = 0; i < screens.size(); ++i) {
        if (neededScreens[i]) {
            frames[i] = screens[i]->grabWindow(0);
        }
    }

    m_previewCanvas->setScreenFrames(frames);
    if (m_studioMode) {
        m_programCanvas->setScreenFrames(frames);
    }

    // Aktif Kayıt veya Yayın varsa Program sahnesini tek seferde kompozitleyip FFmpeg'e borula
    bool needProgramOutput = (m_isRecording && !m_isRecordPaused) || m_isStreaming;
    if (needProgramOutput && m_programSceneIdx >= 0 && m_programSceneIdx < m_scenes.size()) {
        QImage outFrame = CanvasWidget::renderSceneToImage(
            m_scenes[m_programSceneIdx], m_settings.canvasWidth, m_settings.canvasHeight, frames);

        if (m_isRecording && !m_isRecordPaused && m_recordProcess) {
            pipeFrameToProcess(m_recordProcess, outFrame);
        }
        if (m_isStreaming && m_streamProcess) {
            pipeFrameToProcess(m_streamProcess, outFrame);
        }
    }

    // Ses karıştırıcısı VU metre animasyonu (doğal sinyal tepkisi + peak hold düşüşü)
    auto *rng = QRandomGenerator::global();
    for (int i = 0; i < m_audioChannels.size() && i < m_mixerStrips.size(); ++i) {
        auto &ch = m_audioChannels[i];
        if (ch.muted || ch.volume == 0) {
            ch.levelL *= 0.6;
            ch.levelR *= 0.6;
            ch.peakL *= 0.85;
            ch.peakR *= 0.85;
        } else {
            double volScale = ch.volume / 100.0;
            double rawL = rng->generateDouble() * 0.72 * volScale;
            double rawR = qBound(0.0, rawL + (rng->generateDouble() - 0.5) * 0.14, 1.0);
            if (ch.noiseGate && rawL < 0.18) { rawL = 0.02; rawR = 0.02; }
            if (ch.noiseSuppression) { rawL *= 0.90; rawR *= 0.90; }

            ch.levelL = ch.levelL * 0.55 + rawL * 0.45;
            ch.levelR = ch.levelR * 0.55 + rawR * 0.45;
            ch.peakL = qMax(ch.levelL, ch.peakL - 0.015);
            ch.peakR = qMax(ch.levelR, ch.peakR - 0.015);
        }
        m_mixerStrips[i]->updateMeter(ch.levelL, ch.levelR, ch.peakL, ch.peakR, ch.muted);
    }

    // Performans ölçümü
    m_lastRenderMs = tickTimer.nsecsElapsed() / 1e6;
    m_frameCounter++;
    if (m_fpsClock.elapsed() >= 1000) {
        m_measuredFps = m_frameCounter * 1000.0 / m_fpsClock.elapsed();
        m_frameCounter = 0;
        m_fpsClock.restart();
    }
}

void MainWindow::onStatusTimerTick() {
    if (m_isStreaming) m_streamSeconds++;
    if (m_isRecording && !m_isRecordPaused) m_recordSeconds++;

    m_liveStatusLabel->setText("LIVE: " + formatDuration(m_streamSeconds));
    m_liveStatusLabel->setStyleSheet(m_isStreaming
                                         ? "color: #ff5555; font-weight: bold;" : "color: #9ba3b5;");

    QString recPrefix = m_isRecordPaused ? "REC (DURAKLATILDI): " : "REC: ";
    m_recStatusLabel->setText(recPrefix + formatDuration(m_recordSeconds));
    m_recStatusLabel->setStyleSheet(m_isRecording
                                        ? (m_isRecordPaused ? "color: #f1c40f; font-weight: bold;" : "color: #ff5555; font-weight: bold;")
                                        : "color: #9ba3b5;");

    m_dropStatusLabel->setText(QString("Atlanan Kare: %1").arg(m_droppedFrames));
    m_perfStatusLabel->setText(QString("Render: %1 ms | FPS: %2 / %3")
                                   .arg(m_lastRenderMs, 0, 'f', 1)
                                   .arg(m_measuredFps, 0, 'f', 1)
                                   .arg(m_settings.fps));
}

// ============================================================================
// SAHNE İŞLEMLERİ
// ============================================================================

void MainWindow::onSceneSelected(int row) {
    if (row < 0 || row >= m_scenes.size()) return;
    int oldProgram = m_programSceneIdx;
    m_previewSceneIdx = row;
    m_selectedSourceIdx = -1;

    // Stüdyo modu kapalıysa seçilen sahne doğrudan canlı (Program) olur ve geçiş oynatılır
    if (!m_studioMode) {
        if (oldProgram != row && oldProgram >= 0 && oldProgram < m_scenes.size()) {
            QImage prevImg = CanvasWidget::renderSceneToImage(
                m_scenes[oldProgram], m_settings.canvasWidth, m_settings.canvasHeight, {});
            auto tType = static_cast<TransitionType>(m_transitionCombo->currentData().toInt());
            m_previewCanvas->startTransition(prevImg, tType, m_transitionDurationSpin->value());
        }
        m_programSceneIdx = row;
    }

    bindCanvasesToScenes();
    refreshSourceList();
    appendLog("INFO", "Sahne seçildi: " + m_scenes[row].name);
}

void MainWindow::onAddScene() {
    bool ok = false;
    QString name = QInputDialog::getText(this, "Yeni Sahne", "Sahne adı:",
                                         QLineEdit::Normal,
                                         QString("Sahne %1").arg(m_scenes.size() + 1), &ok);
    if (!ok || name.trimmed().isEmpty()) return;

    Scene s;
    s.name = name.trimmed();
    m_scenes.push_back(s);
    m_previewSceneIdx = m_scenes.size() - 1;
    if (!m_studioMode) m_programSceneIdx = m_previewSceneIdx;
    refreshSceneList();
    refreshSourceList();
    bindCanvasesToScenes();
}

void MainWindow::onRemoveScene() {
    if (m_scenes.size() <= 1) {
        QMessageBox::information(this, "Uyarı", "En az bir sahne bulunmalıdır.");
        return;
    }
    if (m_previewSceneIdx < 0 || m_previewSceneIdx >= m_scenes.size()) return;
    m_scenes.removeAt(m_previewSceneIdx);
    m_previewSceneIdx = qBound(0, m_previewSceneIdx, m_scenes.size() - 1);
    m_programSceneIdx = qBound(0, m_programSceneIdx, m_scenes.size() - 1);
    refreshSceneList();
    refreshSourceList();
    bindCanvasesToScenes();
}

void MainWindow::onRenameScene() {
    if (m_previewSceneIdx < 0 || m_previewSceneIdx >= m_scenes.size()) return;
    bool ok = false;
    QString name = QInputDialog::getText(this, "Sahneyi Yeniden Adlandır", "Yeni ad:",
                                         QLineEdit::Normal, m_scenes[m_previewSceneIdx].name, &ok);
    if (ok && !name.trimmed().isEmpty()) {
        m_scenes[m_previewSceneIdx].name = name.trimmed();
        refreshSceneList();
    }
}

void MainWindow::onDuplicateScene() {
    if (m_previewSceneIdx < 0 || m_previewSceneIdx >= m_scenes.size()) return;
    Scene copy = m_scenes[m_previewSceneIdx];
    copy.name += " (Kopya)";
    for (auto &src : copy.sources) src.id = QUuid::createUuid().toString();
    m_scenes.insert(m_previewSceneIdx + 1, copy);
    m_previewSceneIdx++;
    if (!m_studioMode) m_programSceneIdx = m_previewSceneIdx;
    refreshSceneList();
    refreshSourceList();
    bindCanvasesToScenes();
}

void MainWindow::onMoveSceneUp() {
    if (m_previewSceneIdx <= 0) return;
    m_scenes.swapItemsAt(m_previewSceneIdx, m_previewSceneIdx - 1);
    if (m_programSceneIdx == m_previewSceneIdx) m_programSceneIdx--;
    else if (m_programSceneIdx == m_previewSceneIdx - 1) m_programSceneIdx++;
    m_previewSceneIdx--;
    refreshSceneList();
    bindCanvasesToScenes();
}

void MainWindow::onMoveSceneDown() {
    if (m_previewSceneIdx < 0 || m_previewSceneIdx >= m_scenes.size() - 1) return;
    m_scenes.swapItemsAt(m_previewSceneIdx, m_previewSceneIdx + 1);
    if (m_programSceneIdx == m_previewSceneIdx) m_programSceneIdx++;
    else if (m_programSceneIdx == m_previewSceneIdx + 1) m_programSceneIdx--;
    m_previewSceneIdx++;
    refreshSceneList();
    bindCanvasesToScenes();
}

// ============================================================================
// KAYNAK İŞLEMLERİ
// ============================================================================

void MainWindow::onSourceSelectedFromList(int row) {
    m_selectedSourceIdx = row;
    m_previewCanvas->setSelectedIndex(row);
}

void MainWindow::onSourceSelectedFromCanvas(int index) {
    m_selectedSourceIdx = index;
    m_sourcesList->blockSignals(true);
    m_sourcesList->setCurrentRow(index);
    m_sourcesList->blockSignals(false);
}

void MainWindow::onAddSourcePopup() {
    QMenu menu(this);
    menu.addAction("Ekran Yakalama", [this]() { addSourceOfType(SourceType::DisplayCapture); });
    menu.addAction("Metin / Başlık", [this]() { addSourceOfType(SourceType::TextOverlay); });
    menu.addAction("Görsel / Logo",  [this]() { addSourceOfType(SourceType::ImageSource); });
    menu.addAction("Renk Kaynağı",   [this]() { addSourceOfType(SourceType::ColorSource); });
    menu.addAction("Canlı Saat",     [this]() { addSourceOfType(SourceType::ClockOverlay); });
    menu.addAction("Kamera Katmanı", [this]() { addSourceOfType(SourceType::TestCamera); });
    menu.exec(QCursor::pos());
}

void MainWindow::addSourceOfType(SourceType type) {
    if (m_previewSceneIdx < 0 || m_previewSceneIdx >= m_scenes.size()) return;
    auto &sources = m_scenes[m_previewSceneIdx].sources;

    SourceItem item;
    item.id = QUuid::createUuid().toString();
    item.type = type;
    item.name = QString("%1 %2").arg(sourceTypeToString(type)).arg(sources.size() + 1);

    switch (type) {
    case SourceType::DisplayCapture:
        item.rect = QRectF(0, 0, m_settings.canvasWidth, m_settings.canvasHeight);
        break;
    case SourceType::TextOverlay:
        item.rect = QRectF(260, 120, 760, 140);
        item.textContent = "Yeni Metin Katmanı";
        break;
    case SourceType::ImageSource: {
        item.rect = QRectF(200, 200, 480, 320);
        QString f = QFileDialog::getOpenFileName(this, "Görsel Seç", "", "Görseller (*.png *.jpg *.jpeg *.bmp *.webp)");
        if (!f.isEmpty()) {
            item.imagePath = f;
            item.cachedPixmap = QPixmap(f);
        }
        break;
    }
    case SourceType::ColorSource:
        item.rect = QRectF(300, 200, 600, 350);
        item.color = QColor(52, 101, 164);
        break;
    case SourceType::ClockOverlay:
        item.rect = QRectF(1460, 40, 410, 80);
        item.font = QFont("Consolas", 26, QFont::Bold);
        break;
    case SourceType::TestCamera:
        item.rect = QRectF(1440, 720, 440, 300);
        break;
    }

    // Yeni kaynak en üste (index 0) eklenir
    sources.prepend(item);
    m_selectedSourceIdx = 0;
    refreshSourceList();
    m_previewCanvas->update();
    appendLog("INFO", "Kaynak eklendi: " + item.name);
}

void MainWindow::onRemoveSource() {
    if (m_previewSceneIdx < 0 || m_previewSceneIdx >= m_scenes.size()) return;
    auto &sources = m_scenes[m_previewSceneIdx].sources;
    if (m_selectedSourceIdx < 0 || m_selectedSourceIdx >= sources.size()) return;

    QString removed = sources[m_selectedSourceIdx].name;
    sources.removeAt(m_selectedSourceIdx);
    m_selectedSourceIdx = qMin(m_selectedSourceIdx, sources.size() - 1);
    refreshSourceList();
    m_previewCanvas->update();
    appendLog("INFO", "Kaynak silindi: " + removed);
}

void MainWindow::onEditSourceProperties() {
    if (m_previewSceneIdx < 0 || m_previewSceneIdx >= m_scenes.size()) return;
    auto &sources = m_scenes[m_previewSceneIdx].sources;
    if (m_selectedSourceIdx < 0 || m_selectedSourceIdx >= sources.size()) return;

    SourcePropertiesDialog dlg(sources[m_selectedSourceIdx], m_settings.canvasWidth, m_settings.canvasHeight, this);
    if (dlg.exec() == QDialog::Accepted) {
        dlg.applyToItem();
        refreshSourceList();
        m_previewCanvas->update();
    }
}

void MainWindow::onToggleSourceVisibility() {
    if (m_previewSceneIdx < 0 || m_previewSceneIdx >= m_scenes.size()) return;
    auto &sources = m_scenes[m_previewSceneIdx].sources;
    if (m_selectedSourceIdx < 0 || m_selectedSourceIdx >= sources.size()) return;

    sources[m_selectedSourceIdx].visible = !sources[m_selectedSourceIdx].visible;
    refreshSourceList();
    m_previewCanvas->update();
}

void MainWindow::onToggleSourceLock() {
    if (m_previewSceneIdx < 0 || m_previewSceneIdx >= m_scenes.size()) return;
    auto &sources = m_scenes[m_previewSceneIdx].sources;
    if (m_selectedSourceIdx < 0 || m_selectedSourceIdx >= sources.size()) return;

    sources[m_selectedSourceIdx].locked = !sources[m_selectedSourceIdx].locked;
    refreshSourceList();
    m_previewCanvas->update();
}

void MainWindow::onMoveSourceUp() {
    if (m_previewSceneIdx < 0 || m_previewSceneIdx >= m_scenes.size()) return;
    auto &sources = m_scenes[m_previewSceneIdx].sources;
    if (m_selectedSourceIdx <= 0 || m_selectedSourceIdx >= sources.size()) return;

    sources.swapItemsAt(m_selectedSourceIdx, m_selectedSourceIdx - 1);
    m_selectedSourceIdx--;
    refreshSourceList();
    m_previewCanvas->update();
}

void MainWindow::onMoveSourceDown() {
    if (m_previewSceneIdx < 0 || m_previewSceneIdx >= m_scenes.size()) return;
    auto &sources = m_scenes[m_previewSceneIdx].sources;
    if (m_selectedSourceIdx < 0 || m_selectedSourceIdx >= sources.size() - 1) return;

    sources.swapItemsAt(m_selectedSourceIdx, m_selectedSourceIdx + 1);
    m_selectedSourceIdx++;
    refreshSourceList();
    m_previewCanvas->update();
}

void MainWindow::fitSourceToCanvas(int index) {
    if (m_previewSceneIdx < 0 || m_previewSceneIdx >= m_scenes.size()) return;
    auto &sources = m_scenes[m_previewSceneIdx].sources;
    if (index < 0 || index >= sources.size() || sources[index].locked) return;
    sources[index].rect = QRectF(0, 0, m_settings.canvasWidth, m_settings.canvasHeight);
    m_previewCanvas->update();
}

void MainWindow::centerSourceOnCanvas(int index) {
    if (m_previewSceneIdx < 0 || m_previewSceneIdx >= m_scenes.size()) return;
    auto &sources = m_scenes[m_previewSceneIdx].sources;
    if (index < 0 || index >= sources.size() || sources[index].locked) return;
    QRectF r = sources[index].rect;
    r.moveCenter(QPointF(m_settings.canvasWidth * 0.5, m_settings.canvasHeight * 0.5));
    sources[index].rect = r;
    m_previewCanvas->update();
}

void MainWindow::onCanvasContextAction(const QString &action, int index) {
    m_selectedSourceIdx = index;
    if (action == "properties")      onEditSourceProperties();
    else if (action == "fit")        fitSourceToCanvas(index);
    else if (action == "center")     centerSourceOnCanvas(index);
    else if (action == "up")         onMoveSourceUp();
    else if (action == "down")       onMoveSourceDown();
    else if (action == "lock")       onToggleSourceLock();
    else if (action == "visibility") onToggleSourceVisibility();
    else if (action == "delete")     onRemoveSource();
}

// ============================================================================
// STÜDYO MODU VE SAHNE GEÇİŞLERİ
// ============================================================================

void MainWindow::onToggleStudioMode(bool checked) {
    m_studioMode = checked;
    m_studioCenterPanel->setVisible(checked);
    m_programCanvas->setVisible(checked);

    if (!checked) {
        m_programSceneIdx = m_previewSceneIdx;
    }
    refreshSceneList();
    bindCanvasesToScenes();
    appendLog("INFO", checked ? "Stüdyo Modu açıldı (Önizleme / Program)." : "Stüdyo Modu kapatıldı.");
}

void MainWindow::onTriggerTransition() {
    if (m_previewSceneIdx < 0 || m_previewSceneIdx >= m_scenes.size()) return;

    QImage prevProgram;
    if (m_programSceneIdx >= 0 && m_programSceneIdx < m_scenes.size()) {
        prevProgram = CanvasWidget::renderSceneToImage(
            m_scenes[m_programSceneIdx], m_settings.canvasWidth, m_settings.canvasHeight, {});
    }

    m_programSceneIdx = m_previewSceneIdx;
    bindCanvasesToScenes();
    refreshSceneList();

    auto tType = static_cast<TransitionType>(m_transitionCombo->currentData().toInt());
    int dur = m_transitionDurationSpin->value();
    m_programCanvas->startTransition(prevProgram, tType, dur);

    appendLog("INFO", "Programa geçiş yapıldı: " + m_scenes[m_programSceneIdx].name);
}

// ============================================================================
// FFMPEG KAYIT VE RTMP YAYIN MOTORU
// ============================================================================

void MainWindow::startFfmpegProcess(QProcess *&proc, const QStringList &args, const QString &tag) {
    stopFfmpegProcess(proc, tag);

    proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::MergedChannels);

    connect(proc, &QProcess::errorOccurred, this, [this, tag](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart) {
            appendLog("HATA", tag + " başlatılamadı: Sistemde 'ffmpeg' bulunamadı (PATH kontrol et).");
            QMessageBox::warning(this, "FFmpeg Bulunamadı",
                                 "Gerçek video kodlama/yayın için sisteminde 'ffmpeg' kurulu ve PATH'e ekli olmalıdır.\n"
                                 "Uygulama önizleme modunda çalışmaya devam edebilir.");
        }
    });

    connect(proc, &QProcess::readyReadStandardOutput, this, [this, proc, tag]() {
        QString out = QString::fromUtf8(proc->readAllStandardOutput()).trimmed();
        if (!out.isEmpty() && out.contains("Error", Qt::CaseInsensitive)) {
            appendLog("FFMPEG-" + tag, out.left(240));
        }
    });

    appendLog("INFO", QString("%1 FFmpeg başlatılıyor: ffmpeg %2").arg(tag, args.join(' ')));
    proc->start("ffmpeg", args);
}

void MainWindow::stopFfmpegProcess(QProcess *&proc, const QString &tag) {
    if (!proc) return;
    if (proc->state() != QProcess::NotRunning) {
        proc->closeWriteChannel(); // MP4/MKV dosya başlığının bozulmadan kapanmasını sağlar
        if (!proc->waitForFinished(3500)) {
            proc->terminate();
            if (!proc->waitForFinished(1500)) proc->kill();
        }
        appendLog("INFO", tag + " FFmpeg işlemi sonlandırıldı.");
    }
    proc->deleteLater();
    proc = nullptr;
}

void MainWindow::pipeFrameToProcess(QProcess *proc, const QImage &frame) {
    if (!proc || proc->state() != QProcess::Running) return;

    // Backpressure koruması: FFmpeg yetişemiyorsa RAM şişmesini önlemek için kareyi atla
    const qint64 maxBuffer = static_cast<qint64>(frame.sizeInBytes()) * 4;
    if (proc->bytesToWrite() > maxBuffer) {
        m_droppedFrames++;
        return;
    }

    QImage bgra = (frame.format() == QImage::Format_ARGB32)
                      ? frame
                      : frame.convertToFormat(QImage::Format_ARGB32);
    proc->write(reinterpret_cast<const char*>(bgra.constBits()), bgra.sizeInBytes());
}

void MainWindow::onToggleRecording() {
    if (!m_isRecording) {
        QDir().mkpath(m_settings.recordingPath);
        QString ts = QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss");
        QString outFile = QDir(m_settings.recordingPath)
                              .filePath(QString("MiniOBS_%1.%2").arg(ts, m_settings.recordingFormat));

        QStringList args = {
            "-y",
            "-f", "rawvideo",
            "-pix_fmt", "bgra",
            "-s", QString("%1x%2").arg(m_settings.canvasWidth).arg(m_settings.canvasHeight),
            "-r", QString::number(m_settings.fps),
            "-i", "-",
            "-c:v", m_settings.encoder,
            "-preset", "ultrafast",
            "-b:v", m_settings.videoBitrate,
            "-pix_fmt", "yuv420p",
            outFile
        };

        startFfmpegProcess(m_recordProcess, args, "Kayıt");
        m_isRecording = true;
        m_isRecordPaused = false;
        m_recordSeconds = 0;

        m_recordBtn->setText("Kaydı Durdur");
        m_recordBtn->setStyleSheet("background-color: #c0392b; color: white; font-weight: bold;");
        m_pauseRecBtn->setEnabled(true);
        m_pauseRecBtn->setText("Kaydı Duraklat");
        appendLog("INFO", "Kayıt hedefi: " + outFile);
    } else {
        m_isRecording = false;
        m_isRecordPaused = false;
        stopFfmpegProcess(m_recordProcess, "Kayıt");

        m_recordBtn->setText("Kaydı Başlat");
        m_recordBtn->setStyleSheet("");
        m_pauseRecBtn->setEnabled(false);
        m_pauseRecBtn->setText("Kaydı Duraklat");
    }
}

void MainWindow::onTogglePauseRecording() {
    if (!m_isRecording) return;
    m_isRecordPaused = !m_isRecordPaused;
    m_pauseRecBtn->setText(m_isRecordPaused ? "Kayda Devam Et" : "Kaydı Duraklat");
    appendLog("INFO", m_isRecordPaused ? "Kayıt duraklatıldı." : "Kayıt devam ediyor.");
}

void MainWindow::onToggleStreaming() {
    if (!m_isStreaming) {
        if (m_settings.rtmpUrl.isEmpty() || m_settings.streamKey.isEmpty()) {
            QMessageBox::information(this, "Yayın Ayarı Eksik",
                                     "Yayın başlatmak için Ayarlar -> Yayın bölümünden RTMP sunucusu ve yayın anahtarını girmelisin.");
            onOpenSettings();
            return;
        }

        QString targetUrl = m_settings.rtmpUrl;
        if (!targetUrl.endsWith('/')) targetUrl += '/';
        targetUrl += m_settings.streamKey;

        QStringList args = {
            "-re",
            "-f", "rawvideo",
            "-pix_fmt", "bgra",
            "-s", QString("%1x%2").arg(m_settings.canvasWidth).arg(m_settings.canvasHeight),
            "-r", QString::number(m_settings.fps),
            "-i", "-",
            "-f", "lavfi", "-i", "anullsrc=r=44100:cl=stereo",
            "-c:v", m_settings.encoder,
            "-preset", "veryfast",
            "-b:v", m_settings.videoBitrate,
            "-maxrate", m_settings.videoBitrate,
            "-bufsize", "9000k",
            "-pix_fmt", "yuv420p",
            "-g", QString::number(m_settings.fps * 2),
            "-c:a", "aac", "-b:a", "128k",
            "-f", "flv",
            targetUrl
        };

        startFfmpegProcess(m_streamProcess, args, "Yayın");
        m_isStreaming = true;
        m_streamSeconds = 0;
        m_streamBtn->setText("Yayını Durdur");
        m_streamBtn->setStyleSheet("background-color: #c0392b; color: white; font-weight: bold;");
    } else {
        m_isStreaming = false;
        stopFfmpegProcess(m_streamProcess, "Yayın");
        m_streamBtn->setText("Yayını Başlat");
        m_streamBtn->setStyleSheet("");
    }
}

void MainWindow::onToggleVirtualCam() {
    m_isVirtualCam = !m_isVirtualCam;
    m_virtualCamBtn->setText(m_isVirtualCam ? "Sanal Kamerayı Durdur" : "Sanal Kamerayı Başlat");
    m_virtualCamBtn->setStyleSheet(m_isVirtualCam
                                       ? "background-color: #2e7d32; color: white; font-weight: bold;" : "");
    appendLog("INFO", m_isVirtualCam ? "Sanal Kamera çıkışı etkinleştirildi." : "Sanal Kamera durduruldu.");
}

void MainWindow::onOpenSettings() {
    SettingsDialog dlg(m_settings, this);
    if (dlg.exec() == QDialog::Accepted) {
        dlg.applyToSettings();
        m_renderTimer->setInterval(1000 / qMax(1, m_settings.fps));
        bindCanvasesToScenes();
        saveJsonToFile(defaultConfigPath());
        appendLog("INFO", QString("Ayarlar güncellendi (%1x%2 @ %3 FPS).")
                              .arg(m_settings.canvasWidth).arg(m_settings.canvasHeight).arg(m_settings.fps));
    }
}

// ============================================================================
// SES İŞLEMLERİ
// ============================================================================

void MainWindow::onAudioVolumeChanged(int index, int volume) {
    if (index < 0 || index >= m_audioChannels.size()) return;
    m_audioChannels[index].volume = volume;
    if (index < m_mixerStrips.size()) m_mixerStrips[index]->syncControls(m_audioChannels[index]);
}

void MainWindow::onAudioMuteToggled(int index, bool muted) {
    if (index < 0 || index >= m_audioChannels.size()) return;
    m_audioChannels[index].muted = muted;
    if (index < m_mixerStrips.size()) m_mixerStrips[index]->syncControls(m_audioChannels[index]);
}

void MainWindow::onAudioFilterClicked(int index) {
    if (index < 0 || index >= m_audioChannels.size()) return;
    auto &ch = m_audioChannels[index];

    QDialog dlg(this);
    dlg.setWindowTitle("Ses Filtreleri - " + ch.name);
    auto *lay = new QVBoxLayout(&dlg);
    auto *nsCheck = new QCheckBox("Gürültü Bastırma (RNNoise tarzı)", &dlg);
    nsCheck->setChecked(ch.noiseSuppression);
    auto *ngCheck = new QCheckBox("Gürültü Eşiği (Noise Gate)", &dlg);
    ngCheck->setChecked(ch.noiseGate);
    lay->addWidget(nsCheck);
    lay->addWidget(ngCheck);

    auto *btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    lay->addWidget(btns);

    if (dlg.exec() == QDialog::Accepted) {
        ch.noiseSuppression = nsCheck->isChecked();
        ch.noiseGate = ngCheck->isChecked();
        appendLog("INFO", ch.name + " ses filtreleri güncellendi.");
    }
}

void MainWindow::onAddAudioChannel() {
    bool ok = false;
    QString name = QInputDialog::getText(this, "Ses Kanalı Ekle", "Kanal adı:",
                                         QLineEdit::Normal, "Harici Ses Girişi", &ok);
    if (!ok || name.trimmed().isEmpty()) return;
    m_audioChannels.push_back({name.trimmed(), 80, false, false, false, 0, 0, 0, 0});
    rebuildAudioMixer();
}

// ============================================================================
// JSON KAYDETME / YÜKLEME VE YARDIMCILAR
// ============================================================================

QString MainWindow::defaultConfigPath() const {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return QDir(dir).filePath("miniobs_collection.json");
}

void MainWindow::saveJsonToFile(const QString &filePath) {
    QJsonObject root;

    QJsonObject cfg;
    cfg["canvasWidth"]     = m_settings.canvasWidth;
    cfg["canvasHeight"]    = m_settings.canvasHeight;
    cfg["fps"]             = m_settings.fps;
    cfg["recordingPath"]   = m_settings.recordingPath;
    cfg["recordingFormat"] = m_settings.recordingFormat;
    cfg["videoBitrate"]    = m_settings.videoBitrate;
    cfg["encoder"]         = m_settings.encoder;
    cfg["streamService"]   = m_settings.streamService;
    cfg["rtmpUrl"]         = m_settings.rtmpUrl;
    cfg["showGrid"]        = m_settings.showGrid;
    cfg["snapToEdges"]     = m_settings.snapToEdges;
    root["settings"] = cfg;

    QJsonArray scenesArr;
    for (const auto &sc : m_scenes) {
        QJsonObject scObj;
        scObj["name"] = sc.name;
        QJsonArray srcArr;
        for (const auto &src : sc.sources) {
            QJsonObject so;
            so["id"]          = src.id;
            so["name"]        = src.name;
            so["type"]        = static_cast<int>(src.type);
            so["x"]           = src.rect.x();
            so["y"]           = src.rect.y();
            so["w"]           = src.rect.width();
            so["h"]           = src.rect.height();
            so["opacity"]     = src.opacity;
            so["rotation"]    = src.rotation;
            so["brightness"]  = src.brightness;
            so["visible"]     = src.visible;
            so["locked"]      = src.locked;
            so["screenIndex"] = src.screenIndex;
            so["textContent"] = src.textContent;
            so["font"]        = src.font.toString();
            so["color"]       = src.color.name(QColor::HexArgb);
            so["bgColor"]     = src.bgColor.name(QColor::HexArgb);
            so["clockFormat"] = src.clockFormat;
            so["imagePath"]   = src.imagePath;
            srcArr.append(so);
        }
        scObj["sources"] = srcArr;
        scenesArr.append(scObj);
    }
    root["scenes"] = scenesArr;

    QFile file(filePath);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
        file.close();
    }
}

bool MainWindow::loadJsonFromFile(const QString &filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) return false;

    QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    file.close();
    if (!doc.isObject()) return false;

    QJsonObject root = doc.object();
    if (root.contains("settings")) {
        QJsonObject cfg = root["settings"].toObject();
        m_settings.canvasWidth     = cfg["canvasWidth"].toInt(1920);
        m_settings.canvasHeight    = cfg["canvasHeight"].toInt(1080);
        m_settings.fps             = cfg["fps"].toInt(30);
        if (!cfg["recordingPath"].toString().isEmpty())
            m_settings.recordingPath = cfg["recordingPath"].toString();
        m_settings.recordingFormat = cfg["recordingFormat"].toString("mp4");
        m_settings.videoBitrate    = cfg["videoBitrate"].toString("4500k");
        m_settings.encoder         = cfg["encoder"].toString("libx264");
        m_settings.streamService   = cfg["streamService"].toString("Twitch");
        m_settings.rtmpUrl         = cfg["rtmpUrl"].toString("rtmp://live.twitch.tv/app/");
        m_settings.showGrid        = cfg["showGrid"].toBool(false);
        m_settings.snapToEdges     = cfg["snapToEdges"].toBool(true);
    }

    QVector<Scene> loaded;
    for (const auto &v : root["scenes"].toArray()) {
        QJsonObject scObj = v.toObject();
        Scene sc;
        sc.name = scObj["name"].toString("Sahne");
        for (const auto &sv : scObj["sources"].toArray()) {
            QJsonObject so = sv.toObject();
            SourceItem src;
            src.id          = so["id"].toString(QUuid::createUuid().toString());
            src.name        = so["name"].toString("Kaynak");
            src.type        = static_cast<SourceType>(so["type"].toInt(3));
            src.rect        = QRectF(so["x"].toDouble(), so["y"].toDouble(),
                              so["w"].toDouble(640), so["h"].toDouble(360));
            src.opacity     = so["opacity"].toDouble(1.0);
            src.rotation    = so["rotation"].toDouble(0.0);
            src.brightness  = so["brightness"].toDouble(0.0);
            src.visible     = so["visible"].toBool(true);
            src.locked      = so["locked"].toBool(false);
            src.screenIndex = so["screenIndex"].toInt(0);
            src.textContent = so["textContent"].toString();
            src.font.fromString(so["font"].toString());
            src.color       = QColor(so["color"].toString("#ffffffff"));
            src.bgColor     = QColor(so["bgColor"].toString("#8c000000"));
            src.clockFormat = so["clockFormat"].toString("HH:mm:ss | dd.MM.yyyy");
            src.imagePath   = so["imagePath"].toString();
            if (!src.imagePath.isEmpty()) src.cachedPixmap = QPixmap(src.imagePath);
            sc.sources.push_back(src);
        }
        loaded.push_back(sc);
    }

    if (loaded.isEmpty()) return false;
    m_scenes = loaded;
    m_audioChannels = {
        {"Masaüstü Sesi", 85, false, false, false, 0, 0, 0, 0},
        {"Mikrofon / Aux", 95, false, true, true, 0, 0, 0, 0},
        {"Medya Kaynağı", 70, true, false, false, 0, 0, 0, 0}
    };
    return true;
}

void MainWindow::onSaveCollection() {
    QString f = QFileDialog::getSaveFileName(this, "Sahne Koleksiyonunu Kaydet", "sahne_koleksiyonu.json", "JSON (*.json)");
    if (f.isEmpty()) return;
    saveJsonToFile(f);
    appendLog("INFO", "Koleksiyon kaydedildi: " + f);
}

void MainWindow::onLoadCollection() {
    QString f = QFileDialog::getOpenFileName(this, "Sahne Koleksiyonunu Yükle", "", "JSON (*.json)");
    if (f.isEmpty()) return;
    if (loadJsonFromFile(f)) {
        m_previewSceneIdx = 0;
        m_programSceneIdx = 0;
        refreshSceneList();
        refreshSourceList();
        rebuildAudioMixer();
        bindCanvasesToScenes();
        appendLog("INFO", "Koleksiyon yüklendi: " + f);
    }
}

void MainWindow::onResetDefaultScenes() {
    populateDefaultSetup();
    refreshSceneList();
    refreshSourceList();
    rebuildAudioMixer();
    bindCanvasesToScenes();
    appendLog("INFO", "Varsayılan sahne şablonu geri yüklendi.");
}

void MainWindow::onOpenRecordingsFolder() {
    QDir().mkpath(m_settings.recordingPath);
    QDesktopServices::openUrl(QUrl::fromLocalFile(m_settings.recordingPath));
}

void MainWindow::onCheckFfmpeg() {
    QProcess check;
    check.start("ffmpeg", {"-version"});
    if (check.waitForFinished(2500) && check.exitCode() == 0) {
        QString firstLine = QString::fromUtf8(check.readAllStandardOutput()).section('\n', 0, 0);
        QMessageBox::information(this, "FFmpeg Hazır", "Sistemde FFmpeg algılandı:\n\n" + firstLine);
        appendLog("INFO", "FFmpeg doğrulandı: " + firstLine);
    } else {
        QMessageBox::warning(this, "FFmpeg Eksik",
                             "Sistemde 'ffmpeg' komutu çalıştırılamadı.\n"
                             "Gerçek MP4/MKV kaydı ve RTMP yayını için FFmpeg kurup PATH'e eklemen gerekir.");
    }
}

void MainWindow::onResetLayout() {
    for (auto *dock : {m_scenesDock, m_sourcesDock, m_mixerDock, m_transitionsDock, m_controlsDock}) {
        dock->setFloating(false);
        dock->setVisible(true);
    }
    addDockWidget(Qt::BottomDockWidgetArea, m_scenesDock);
    splitDockWidget(m_scenesDock, m_sourcesDock, Qt::Horizontal);
    splitDockWidget(m_sourcesDock, m_mixerDock, Qt::Horizontal);
    splitDockWidget(m_mixerDock, m_transitionsDock, Qt::Horizontal);
    splitDockWidget(m_transitionsDock, m_controlsDock, Qt::Horizontal);
}

void MainWindow::appendLog(const QString &level, const QString &message) {
    if (!m_logView) return;
    QString line = QString("[%1] [%2] %3")
                       .arg(QDateTime::currentDateTime().toString("HH:mm:ss"), level, message);
    m_logView->appendPlainText(line);
}

QString MainWindow::formatDuration(qint64 seconds) const {
    qint64 h = seconds / 3600;
    qint64 m = (seconds % 3600) / 60;
    qint64 s = seconds % 60;
    return QString("%1:%2:%3")
        .arg(h, 2, 10, QChar('0'))
        .arg(m, 2, 10, QChar('0'))
        .arg(s, 2, 10, QChar('0'));
}