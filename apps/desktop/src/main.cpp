#include <wx/wx.h>

#include <ohs/version.hpp>

class App final : public wxApp
{
public:
    bool OnInit() override
    {
        auto* frame = new wxFrame(nullptr, wxID_ANY, wxString(ohs::app_title()));
        frame->Show(true);
        return true;
    }
};

wxIMPLEMENT_APP(App);
