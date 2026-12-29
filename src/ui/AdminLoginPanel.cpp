#include "ui/AdminLoginPanel.h"

#include "ui_AdminLoginPanel.h"

AdminLoginPanel::AdminLoginPanel(QWidget* parent)
    : QWidget(parent), ui(new Ui::AdminLoginPanel) {
    ui->setupUi(this);

    connect(ui->loginButton, &QPushButton::clicked, this, &AdminLoginPanel::loginRequested);
    connect(ui->passwordEdit, &QLineEdit::returnPressed, this, &AdminLoginPanel::loginRequested);
}

AdminLoginPanel::~AdminLoginPanel() {
    delete ui;
}
