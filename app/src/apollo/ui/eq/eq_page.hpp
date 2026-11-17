// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <QPointer>
#include <QString>
#include <QTimer>
#include <optional>
#include <string>
#include <vector>

#include "apollo/eq/eq_profile.hpp"
#include "apollo/ui/shell/pages.hpp"

namespace apollo::ui {

struct PageEnv;
class EqGraph;
class FilePortal;
class FilterRow;
class IconButton;
class NumberBox;
class PageHeader;
class PillButton;
class ProfileRow;
class ScrollView;
class Segmented;
class Switch;
class Text;

/// The Equalizer (EqScreen): the profiles on the left (which one this output uses, a menu per profile, paste or
/// open an AutoEq export), the edited profile on the right (ears, response graph, preamp, filters). Everything is
/// read from and written through the session's EqController; the page keeps only what is being edited.
class EqPage : public Page {
    Q_OBJECT

public:
    enum class Ear { Left, Right };

    EqPage(PageEnv& env, QQuickItem* parent = nullptr);

    /// The profile shown on the right: the one picked for editing, else the one in use. Null when there is none.
    const EqProfile* editing() const;
    Ear ear() const { return ear_; }
    void setEar(Ear ear);
    /// The channel being edited (the right ear's when it is chosen and exists).
    const EqChannel* channel() const;

    /// What the profile list's actions do, also used by the menu and tests.
    void pick(const std::string& id);
    void edit(const std::string& id);
    /// Imports an export's text; on success it becomes the profile being edited. False when it doesn't parse.
    bool importText(const QString& name, const QString& text);
    /// Paste: the import dialog. Open file: the portal, or the dialog when there is no portal.
    void openPasteDialog();
    void openFilePicker();
    void openMenu(const std::string& id, QPointF scenePos);

    /// Edits of the profile being edited.
    void setFilter(int index, const EqFilter& filter);
    void removeFilter(int index);
    void addFilter();
    void setPreamp(double db);
    void splitEars();
    void joinEars();

    // Parts, for tests and the demo.
    EqGraph* graph() const { return graph_; }
    ProfileRow* noneRow() const { return noneRow_; }
    const std::vector<ProfileRow*>& profileRows() const { return profileRows_; }
    const std::vector<FilterRow*>& filterRows() const { return filterRows_; }
    Switch* enableSwitch() const { return enable_; }
    Switch* autoSwitch() const { return autoSwitch_; }
    PillButton* addButton() const { return add_; }
    const QString& subtitle() const { return subtitle_; }
    /// Lays the page out now instead of before the next frame (tests).
    void relayout() { updatePolish(); }
    QString preampText() const;

protected:
    void geometryChange(const QRectF& next, const QRectF& previous) override;
    void updatePolish() override;

private:
    void render();
    void renderProfiles();
    void renderEditor();
    void syncFilterRows(const EqChannel& channel);
    int sampleRate() const;
    /// Writes `channel` into the edited ear and saves. While a handle is dragged the change shows at once and is
    /// saved at most every DRAG_SAVE_MS (each save writes the profile file and updates the audio).
    void write(const EqChannel& channel, bool dragging = false);
    void save(const EqProfile& profile);
    void flushDrag();
    void layoutEditor(double x, double top, double width, double bottom);

    PageEnv& env_;
    std::optional<std::string> editingId_;
    /// The ear choice belongs to one profile; picking another starts on the left again.
    std::string earFor_;
    Ear ear_ = Ear::Left;
    /// The dragged state not yet saved.
    std::optional<EqProfile> preview_;
    QTimer dragSave_;
    bool dragPending_ = false;
    int rate_ = 0;

    QString subtitle_;
    PageHeader* header_;
    QQuickItem* toggle_;
    Text* state_;
    Switch* enable_;

    Text* section_;
    ProfileRow* noneRow_;
    ScrollView* list_;
    std::vector<ProfileRow*> profileRows_;
    PillButton* paste_;
    PillButton* openFile_;
    FilePortal* portal_ = nullptr;

    Text* empty_;
    QQuickItem* editor_;
    Text* name_;
    Segmented* ears_;
    PillButton* join_;
    PillButton* split_;
    EqGraph* graph_;
    Text* preampLabel_;
    Text* autoValue_;
    NumberBox* preampBox_;
    Switch* autoSwitch_;
    Text* autoNote_;
    std::vector<Text*> columns_;
    ScrollView* filters_;
    std::vector<FilterRow*> filterRows_;
    PillButton* add_;
};

}  // namespace apollo::ui
