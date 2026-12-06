#ifndef PERKEYSTUDIODIALOG_H
#define PERKEYSTUDIODIALOG_H

#include "keyboard_layout.h"

#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QFrame>
#include <QLabel>
#include <QMap>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPoint>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QSpinBox>
#include <QString>
#include <QVector>
#include <QWheelEvent>
#include <QWidget>

class KlcController;

class KeyCapButton : public QWidget {
    Q_OBJECT
public:
    explicit KeyCapButton(const KeyDefinition &def, QWidget *parent = nullptr);

    const KeyDefinition &definition() const { return m_def; }
    void setDefinition(const KeyDefinition &def);

    int msiCode() const { return m_def.msiCode; }
    const QString &keyId() const { return m_def.id; }
    const QString &label() const { return m_def.label; }
    int groupFlags() const { return m_def.groupFlags; }
    double unitWidth() const { return m_def.unitWidth; }
    double unitHeight() const { return m_def.unitHeight; }
    double posX() const { return m_def.x; }
    double posY() const { return m_def.y; }
    int column() const { return m_def.column; }
    int row() const { return m_def.row; }

    void setPositionUnits(double x, double y);
    void setSizeUnits(double width, double height);

    bool isBorderKey() const { return m_isBorder; }
    void setBorderKey(bool border) { m_isBorder = border; }

    bool isHovered() const { return m_hovered; }
    void setUnitPixels(double unitPx);

    QColor color() const { return m_color; }
    void setColor(const QColor &color);

    bool isSelected() const { return m_selected; }
    void setSelected(bool selected);

    bool isEditMode() const { return m_editMode; }
    void setEditMode(bool enabled);

signals:
    void clicked(KeyCapButton *btn, Qt::KeyboardModifiers modifiers);
    void editPressed(KeyCapButton *btn, const QPoint &globalPos, Qt::KeyboardModifiers modifiers);
    void editMoved(KeyCapButton *btn, const QPoint &globalPos, Qt::KeyboardModifiers modifiers);
    void editReleased(KeyCapButton *btn, const QPoint &globalPos, Qt::KeyboardModifiers modifiers);
    void contextMenuRequested(KeyCapButton *btn, const QPoint &globalPos);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    void refreshTooltip();

    KeyDefinition m_def;
    QColor m_color = QColor(245, 39, 197);
    bool m_selected = false;
    bool m_hovered = false;
    bool m_editMode = false;
    bool m_isBorder = false;
    double m_unitPx = 46.0;
};

class KeyboardCanvasWidget : public QWidget {
    Q_OBJECT
public:
    explicit KeyboardCanvasWidget(QWidget *parent = nullptr);

    QList<KeyCapButton *> allKeys() const { return m_keys; }
    QList<KeyDefinition> layoutKeys() const;
    KeyCapButton *findKey(int msiCode) const;
    KeyCapButton *findKeyById(const QString &keyId) const;
    KeyCapButton *activeKey() const { return m_activeKey; }

    void setLayoutKeys(const QList<KeyDefinition> &keys, const QMap<int, QColor> &preserveColors = {});
    KeyCapButton *addKey(const KeyDefinition &def, const QColor &initialColor = QColor(245, 39, 197));
    bool updateKeyDefinition(const QString &keyId, const KeyDefinition &updated);
    int removeKeysById(const QStringList &keyIds);
    bool moveKey(const QString &keyId, double x, double y);

    bool isEditMode() const { return m_editMode; }
    void setEditMode(bool enabled);

    bool isSnapEnabled() const { return m_snapEnabled; }
    void setSnapEnabled(bool enabled) { m_snapEnabled = enabled; }
    void setSnapStep(double step);
    double snapStep() const { return m_snapStep; }

    double keyGap() const { return m_keyGap; }
    void setKeyGap(double gapUnits);

    double zoomFactor() const { return m_zoomFactor; }
    void setZoomFactor(double factor);
    void resetZoom() { setZoomFactor(1.0); }

    double maxLogicalRight() const { return m_maxLogicalRight; }
    double maxLogicalBottom() const { return m_maxLogicalBottom; }
    double unitPixels() const { return m_unitPx; }
    double originX() const { return m_originX; }
    double originY() const { return m_originY; }

    QPointF suggestNextKeyPosition() const;
    QSize minimumSizeHint() const override;
    QSize sizeHint() const override;

signals:
    void keySelectionChanged();
    void activeKeyChanged(KeyCapButton *key);
    void keyPositionDragged(KeyCapButton *key);
    void layoutChanged();
    void editKeyRequested(KeyCapButton *key);
    void removeKeyRequested(KeyCapButton *key);
    void duplicateKeyRequested(KeyCapButton *key);
    void addKeyAtRequested(double x, double y);
    void zoomChanged(double factor);
    void wheelZoomRequested(int deltaY, const QPoint &canvasPos);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

private slots:
    void onKeyEditPressed(KeyCapButton *btn, const QPoint &globalPos, Qt::KeyboardModifiers modifiers);
    void onKeyEditMoved(KeyCapButton *btn, const QPoint &globalPos, Qt::KeyboardModifiers modifiers);
    void onKeyEditReleased(KeyCapButton *btn, const QPoint &globalPos, Qt::KeyboardModifiers modifiers);
    void onKeyContextMenu(KeyCapButton *btn, const QPoint &globalPos);

private:
    struct DragKeyStart {
        KeyCapButton *btn = nullptr;
        double startX = 0.0;
        double startY = 0.0;
    };

    KeyCapButton *createKeyWidget(const KeyDefinition &def, const QColor &color);
    double baseFitUnitPixels() const;
    void recomputeLayoutMetrics();
    void repositionKeyWidgets();
    double snapValue(double val, bool fineOverride) const;

    QList<KeyCapButton *> m_keys;
    KeyCapButton *m_activeKey = nullptr;
    bool m_isPaintDragging = false;
    bool m_editMode = false;
    bool m_snapEnabled = true;
    double m_snapStep = 0.05;
    double m_keyGap = 0.10;
    double m_zoomFactor = 1.0;

    double m_maxLogicalRight = 15.0;
    double m_maxLogicalBottom = 6.0;
    double m_unitPx = 48.0;
    double m_originX = 14.0;
    double m_originY = 14.0;

    bool m_dragActive = false;
    bool m_dragMoved = false;
    QPoint m_dragStartGlobal;
    QVector<DragKeyStart> m_dragTargets;
};

class KeyEditorDialog : public QDialog {
    Q_OBJECT
public:
    explicit KeyEditorDialog(bool isNewKey,
                             const QList<KeyDefinition> &existingKeys,
                             const KeyDefinition &initialDef,
                             KlcController *controller,
                             const QMap<int, QColor> &currentColors,
                             QWidget *parent = nullptr);

    KeyDefinition resultDefinition() const;

private slots:
    void onCatalogIndexChanged(int index);
    void onFlashHardwareKeyClicked();

private:
    void setupUi(const QList<KeyDefinition> &existingKeys, const KeyDefinition &initialDef);
    void populateCatalog(const QList<KeyDefinition> &existingKeys);

    bool m_isNewKey = true;
    KlcController *m_controller = nullptr;
    QMap<int, QColor> m_currentColors;
    KeyDefinition m_baseDef;

    QComboBox *m_catalogCombo = nullptr;
    QLineEdit *m_labelEdit = nullptr;
    QSpinBox *m_msiCodeSpin = nullptr;
    QDoubleSpinBox *m_xSpin = nullptr;
    QDoubleSpinBox *m_ySpin = nullptr;
    QDoubleSpinBox *m_wSpin = nullptr;
    QDoubleSpinBox *m_hSpin = nullptr;
    QComboBox *m_groupCombo = nullptr;
    QPushButton *m_flashBtn = nullptr;
};

class PerKeyStudioDialog : public QDialog {
    Q_OBJECT
public:
    explicit PerKeyStudioDialog(QWidget *parent = nullptr, KlcController *controller = nullptr);
    ~PerKeyStudioDialog() override;

    KeyboardCanvasWidget *keyboardCanvas() const { return m_keyboardCanvas; }
    QComboBox *layoutPresetCombo() const { return m_layoutCombo; }
    QComboBox *colorModeCombo() const { return m_modeCombo; }
    bool isEditLayoutMode() const { return m_editLayoutBtn && m_editLayoutBtn->isChecked(); }
    void setEditLayoutMode(bool enabled);

    bool selectLayoutPreset(const QString &presetName, bool promptIfDirty = false);
    bool addKeyToLayout(const KeyDefinition &def);
    bool saveLayoutPresetAs(const QString &presetName);
    bool deleteLayoutPreset(const QString &presetName, bool confirm = false);
    bool saveColorModeAs(const QString &modeName, bool activateEffectMode = true);
    bool deleteCustomColorMode(const QString &modeName, bool confirm = false);

signals:
    void effectModeApplied(const QString &modeName);
    void effectModeListChanged();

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

    void onLayoutPresetChanged(int index);
    void onEditLayoutToggled(bool enabled);
    void onSaveLayoutClicked();
    void onSaveLayoutAsClicked();
    void onDeleteLayoutClicked();
    void onExportLayoutClicked();
    void onImportLayoutClicked();
    void onAddKeyClicked();
    void onAddKeyAt(double x, double y);
    void onEditSelectedKeyClicked();
    void onEditSpecificKey(KeyCapButton *key);
    void onDuplicateSpecificKey(KeyCapButton *key);
    void onRemoveSelectedKeysClicked();
    void onRemoveSpecificKey(KeyCapButton *key);
    void onResetLayoutClicked();
    void onSnapToggled(bool enabled);
    void onSnapStepComboChanged(int index);
    void onKeyGapSpinChanged(double value);
    void onZoomInClicked();
    void onZoomOutClicked();
    void onZoomResetClicked();
    void onCanvasZoomChanged(double factor);
    void onActiveKeyChanged(KeyCapButton *key);
    void onKeyInspectorSpinChanged();
    void onCanvasLayoutChanged();

private:
    void setupUi();
    void setupLayoutToolbar(class QVBoxLayout *rootLayout);
    void setupSelectionRow(class QVBoxLayout *rootLayout);
    void setupColorPalette();
    void loadProfiles();
    void loadLayoutPresets();
    void refreshLayoutCombo(const QString &selectName);
    void applyModeColors(const QString &modeName);
    void saveCurrentProfileToSettings(const QString &modeName, bool registerCustom, bool activateEffect);
    QMap<int, QColor> currentKeyColorsMap() const;
    void triggerLivePreviewIfEnabled();
    void updateSelectionCountLabel();
    void updateLayoutActionButtons();
    void syncInspectorFromKey(KeyCapButton *key);
    void setCurrentColor(const QColor &color);
    void setLayoutDirty(bool dirty);
    void syncSnapStepControls(double step);
    void applyZoomPreservingViewport(double newZoom, const QPointF &viewportAnchor);
    KeyCapButton *primaryEditableKey() const;
    void openKeyEditorForNewKey(double x, double y);
    void openKeyEditorForKey(KeyCapButton *key);

    KlcController *m_controller = nullptr;
    KeyboardCanvasWidget *m_keyboardCanvas = nullptr;
    QScrollArea *m_canvasScrollArea = nullptr;
    class QGroupBox *m_keyboardBox = nullptr;

    QComboBox *m_modeCombo = nullptr;
    QPushButton *m_newModeBtn = nullptr;
    QPushButton *m_saveModeBtn = nullptr;
    QPushButton *m_deleteModeBtn = nullptr;

    QComboBox *m_layoutCombo = nullptr;
    QPushButton *m_editLayoutBtn = nullptr;
    QPushButton *m_saveLayoutBtn = nullptr;
    QPushButton *m_saveLayoutAsBtn = nullptr;
    QPushButton *m_deleteLayoutBtn = nullptr;
    QPushButton *m_exportLayoutBtn = nullptr;
    QPushButton *m_importLayoutBtn = nullptr;

    QFrame *m_layoutEditBar = nullptr;
    QPushButton *m_addKeyBtn = nullptr;
    QPushButton *m_editKeyBtn = nullptr;
    QPushButton *m_duplicateKeyBtn = nullptr;
    QPushButton *m_removeKeyBtn = nullptr;
    QPushButton *m_resetLayoutBtn = nullptr;
    QCheckBox *m_snapGridCheck = nullptr;
    QComboBox *m_snapStepCombo = nullptr;
    QDoubleSpinBox *m_keyGapSpin = nullptr;
    QPushButton *m_zoomOutBtn = nullptr;
    QPushButton *m_zoomResetBtn = nullptr;
    QPushButton *m_zoomInBtn = nullptr;
    QLabel *m_inspectorKeyLabel = nullptr;
    QSpinBox *m_inspectorMsiSpin = nullptr;
    QDoubleSpinBox *m_posXSpin = nullptr;
    QDoubleSpinBox *m_posYSpin = nullptr;
    QDoubleSpinBox *m_widthSpin = nullptr;
    QDoubleSpinBox *m_heightSpin = nullptr;
    bool m_updatingInspector = false;

    QString m_activeLayoutName;
    bool m_layoutDirty = false;
    bool m_ignoringLayoutComboChange = false;
    QMap<QString, KeyboardLayoutPreset> m_layoutPresets;

    QLabel *m_currentColorChip = nullptr;
    QLabel *m_currentColorHex = nullptr;
    QColor m_currentColor = QColor(237, 39, 136);

    QCheckBox *m_livePreviewCheck = nullptr;
    QLabel *m_statusLabel = nullptr;
    QLabel *m_selectionCountLabel = nullptr;

    static const QStringList PRESET_NAMES;
};

#endif
