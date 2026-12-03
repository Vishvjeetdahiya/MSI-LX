#ifndef PERKEYSTUDIODIALOG_H
#define PERKEYSTUDIODIALOG_H

#include <QDialog>
#include <QWidget>
#include <QPushButton>
#include <QComboBox>
#include <QLabel>
#include <QCheckBox>
#include <QMap>
#include <QVector>
#include <QColor>
#include <QString>
#include <QMouseEvent>
#include <QPaintEvent>

class KlcController;

enum KeyGroupFlags {
    GroupNone      = 0,
    GroupFunction  = 1 << 0,
    GroupNumber    = 1 << 1,
    GroupAlpha     = 1 << 2,
    GroupWasd      = 1 << 3,
    GroupArrow     = 1 << 4,
    GroupModifier  = 1 << 5,
    GroupNav       = 1 << 6,
    GroupPower     = 1 << 7
};

struct KeyDefinition {
    QString id;
    QString label;
    int msiCode;
    double unitWidth;
    int groupFlags;
    int column;
    int row = 0;
};

class KeyCapButton : public QWidget {
    Q_OBJECT
public:
    explicit KeyCapButton(const KeyDefinition &def, QWidget *parent = nullptr);

    int msiCode() const { return m_def.msiCode; }
    const QString &keyId() const { return m_def.id; }
    const QString &label() const { return m_def.label; }
    int groupFlags() const { return m_def.groupFlags; }
    double unitWidth() const { return m_def.unitWidth; }
    int column() const { return m_def.column; }
    int row() const { return m_def.row; }
    bool isBorderKey() const;

    QColor color() const { return m_color; }
    void setColor(const QColor &color);

    bool isSelected() const { return m_selected; }
    void setSelected(bool selected);

signals:
    void clicked(KeyCapButton *btn, Qt::KeyboardModifiers modifiers);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    KeyDefinition m_def;
    QColor m_color = QColor(245, 39, 197);
    bool m_selected = false;
    bool m_hovered = false;
};

class KeyboardCanvasWidget : public QWidget {
    Q_OBJECT
public:
    explicit KeyboardCanvasWidget(QWidget *parent = nullptr);

    QList<KeyCapButton *> allKeys() const { return m_keys; }
    KeyCapButton *findKey(int msiCode) const;

signals:
    void keySelectionChanged();

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    void buildKeyboardLayout();
    QList<KeyCapButton *> m_keys;
    bool m_isDragging = false;
};

class PerKeyStudioDialog : public QDialog {
    Q_OBJECT
public:
    explicit PerKeyStudioDialog(QWidget *parent = nullptr, KlcController *controller = nullptr);
    ~PerKeyStudioDialog() override;

private slots:
    void onKeyClicked(KeyCapButton *btn, Qt::KeyboardModifiers modifiers);
    void onSelectAllClicked();
    void onClearSelectionClicked();
    void onInvertSelectionClicked();
    void onSelectGroupClicked(int groupFlags);
    void onPaletteColorClicked(const QColor &color);
    void onPickCustomColorClicked();
    void onPaintSelectedClicked();
    void onFillAllClicked();
    void onModeChanged(int index);
    void onNewModeClicked();
    void onSaveModeClicked();
    void onDeleteModeClicked();
    void onApplyFirmwareClicked();
    void onLivePreviewToggled(bool enabled);

private:
    void setupUi();
    void setupColorPalette();
    void loadProfiles();
    void applyModeColors(const QString &modeName);
    void saveCurrentProfileToSettings(const QString &modeName);
    QMap<int, QColor> currentKeyColorsMap() const;
    void triggerLivePreviewIfEnabled();
    void updateSelectionCountLabel();
    void setCurrentColor(const QColor &color);

    KlcController *m_controller = nullptr;
    KeyboardCanvasWidget *m_keyboardCanvas = nullptr;

    QComboBox *m_modeCombo = nullptr;
    QPushButton *m_newModeBtn = nullptr;
    QPushButton *m_saveModeBtn = nullptr;
    QPushButton *m_deleteModeBtn = nullptr;

    QLabel *m_currentColorChip = nullptr;
    QLabel *m_currentColorHex = nullptr;
    QColor m_currentColor = QColor(237, 39, 136);

    QCheckBox *m_livePreviewCheck = nullptr;
    QLabel *m_statusLabel = nullptr;
    QLabel *m_selectionCountLabel = nullptr;

    QMap<QString, QMap<int, QColor>> m_profiles;
    static const QStringList PRESET_NAMES;
};

#endif
