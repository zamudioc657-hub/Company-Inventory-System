#include <wx/wx.h>

// Main Window

class MainFrame : public wxFrame {
    public:
        MainFrame()
            : wxFrame(
                nullptr,
                wxID_ANY,
                "Company Inventory System",
                wxDefaultPosition,
                wxSize(900, 600)
            )
        {
            // Main Panel
            wxPanel* panel = new wxPanel(this);

            // Main Layout
            wxBoxSizer* rootSizer = 
                new wxBoxSizer(wxVERTICAL);

            // Application title
            wxStaticText* title =
                new wxStaticText(
                    panel,
                    wxID_ANY,
                    "Company Inventory System"
                );

            title->SetFont(
                wxFontInfo(18).Bold()   
            );

            rootSizer->Add(
                title,
                0,
                wxALL,
                20
            );

            // Welcome message
            wxStaticText* message =
                new wxStaticText(
                    panel,
                    wxID_ANY,
                    "Your inventory application is running."
                );

            rootSizer->Add(
                message,
                0,
                wxLEFT | wxRIGHT | wxBOTTOM,
                20
            );

            // Test button
            wxButton* testButton =
                new wxButton(
                    panel,
                    wxID_ANY,
                    "Test Button"
                );
                rootSizer->Add(
                    testButton,
                    0,
                    wxLEFT | wxRIGHT | wxBOTTOM,
                    20
                );

                // Handle the button click
                testButton->Bind(
                    wxEVT_BUTTON,

                    [this](wxCommandEvent&){
                        wxMessageBox(
                            "wxWidgets is working!",
                            "Test Successful",
                            wxOK | wxICON_INFORMATION,
                            this
                        );
                    }
                );

                // Apply layout
                panel->SetSizer(rootSizer);
        }
};

// Application Class

class InventoryApp : public wxApp{
    public:
        bool OnInit() override{
            MainFrame* frame =
                new MainFrame();

            frame->Show();

            return true;
        }
};

// Start Application

wxIMPLEMENT_APP(InventoryApp);