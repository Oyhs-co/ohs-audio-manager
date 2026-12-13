#pragma once

#include <ohs/app/lighting_service.hpp>

#include <wx/spinctrl.h>
#include <wx/wx.h>

#include <cstdint>
#include <optional>
#include <vector>

class wxFileConfig;

namespace ohs::ui {

// VS-06.5: panel provisional de iluminación (VS-09.1 lo reemplazará por el
// definitivo). Solo habla con la fachada de aplicación; sin sockets ni audio aquí.
class LightingPanel final : public wxPanel
{
public:
    LightingPanel(wxWindow* parent, ohs::app::LightingService& service, wxFileConfig& config);

private:
    void RefreshFixtures();
    void RefreshScenes();
    [[nodiscard]] std::optional<std::int64_t> SelectedFixtureId() const;
    [[nodiscard]] std::optional<std::int64_t> SelectedSceneId() const;
    void OnCreateFixture();
    void OnDeleteFixture();
    void OnCreateScene();
    void OnDeleteScene();
    void OnAssignChannels();
    void OnStartSequence();
    void OnStopSequence();
    void OnTestSend();
    void ApplyDestination();
    void SetStatus(const wxString& text);
    [[nodiscard]] static wxString ErrorText(ohs::lighting::LightingError error);

    ohs::app::LightingService& service_;
    wxFileConfig& config_;
    wxListBox* fixture_list_ = nullptr;
    wxListBox* scene_list_ = nullptr;
    wxSpinCtrl* step_duration_ = nullptr;
    wxTextCtrl* host_ctrl_ = nullptr;
    wxSpinCtrl* port_ctrl_ = nullptr;
    wxStaticText* status_ = nullptr;
    std::vector<std::int64_t> fixture_ids_;
    std::vector<std::int64_t> scene_ids_;
};

} // namespace ohs::ui
