// SPDX-FileCopyrightText: Copyright 2026 Lichii Project
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QCheckBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

#include "qt_common/config/uisettings.h"
#include "lichii/configuration/configuration_shared.h"
#include "lichii/whats_new_dialog.h"

namespace {

QWidget* Item(const QString& icon, const QString& title, const QString& text) {
    auto* const item = new QWidget;
    item->setObjectName(QStringLiteral("WhatsNewItem"));
    item->setAttribute(Qt::WA_StyledBackground);
    auto* const layout = new QHBoxLayout(item);
    layout->setContentsMargins(0, 12, 0, 12);
    layout->setSpacing(14);

    auto* const badge = new QLabel;
    badge->setObjectName(QStringLiteral("WhatsNewBadge"));
    badge->setFixedSize(36, 36);
    badge->setAlignment(Qt::AlignCenter);
    badge->setPixmap(QIcon(QStringLiteral(":/lichii/icons/whatsnew_%1.png").arg(icon)).pixmap(18));
    layout->addWidget(badge, 0, Qt::AlignTop);

    auto* const column = new QVBoxLayout;
    column->setSpacing(4);
    auto* const heading = new QLabel(title);
    heading->setObjectName(QStringLiteral("WhatsNewHeading"));
    QFont bold = heading->font();
    bold.setBold(true);
    heading->setFont(bold);
    auto* const body = new QLabel(text);
    body->setObjectName(QStringLiteral("WhatsNewText"));
    body->setWordWrap(true);
    column->addWidget(heading);
    column->addWidget(body);
    layout->addLayout(column, 1);
    return item;
}

} // namespace

WhatsNewDialog::WhatsNewDialog(QWidget* parent) : QDialog(parent) {
    setObjectName(QStringLiteral("WhatsNewDialog"));
    setWindowTitle(tr("What's New in TuttiFrutti"));

    auto* const root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* const content = new QWidget;
    auto* const body = new QVBoxLayout(content);
    body->setContentsMargins(24, 20, 24, 8);
    body->setSpacing(0);

    auto* const header = new QHBoxLayout;
    header->setSpacing(14);
    header->setContentsMargins(0, 0, 0, 10);
    auto* const logo = new QLabel;
    logo->setPixmap(QIcon(QStringLiteral(":/icons/default/256x256/lichii.png")).pixmap(44));
    header->addWidget(logo, 0, Qt::AlignTop);
    auto* const titles = new QVBoxLayout;
    titles->setSpacing(3);
    auto* const title = new QLabel(tr("What's new in TuttiFrutti 1.9"));
    title->setObjectName(QStringLiteral("WhatsNewTitle"));
    QFont title_font = title->font();
    title_font.setBold(true);
    title_font.setPointSizeF(title_font.pointSizeF() * 1.35);
    title->setFont(title_font);
    auto* const subtitle = new QLabel(
        tr("The fps of 1.6 back, one Kirby fault closed and more VRAM on big cards. Menus and "
           "shortcuts are where they were."));
    subtitle->setObjectName(QStringLiteral("WhatsNewText"));
    subtitle->setWordWrap(true);
    titles->addWidget(title);
    titles->addWidget(subtitle);
    header->addLayout(titles, 1);
    body->addLayout(header);

    body->addWidget(Item(QStringLiteral("sliders"), tr("The fps of 1.6 are back"),
                         tr("The packages' PGO profile had been trained before the render follower "
                            "work, so clang built the per-draw pipeline configuration and the "
                            "per-method register path with no profile data at all. Retrained on the "
                            "current code: 14.42 to 13.75 ms of GPU thread CPU per frame in Ocarina "
                            "of Time, about 5% more fps.")));
    body->addWidget(Item(QStringLiteral("gamepad"), tr("Kirby Air Riders: one GPU fault closed"),
                         tr("A command list the GPU had written was copied before its writers "
                            "finished, so the game's macros read the previous frame's records as "
                            "counts: 16 corrupted entries in a captured frame, none now. The macro "
                            "DMA write-out covers the other half of that path. The second fault, at "
                            "a fixed address, is still open.")));
    body->addWidget(Item(QStringLiteral("reset"), tr("A loop that never ends is cut"),
                         tr("A loop nested three deep with a broken list spun the GPU for seconds "
                            "and the driver lost the device. One invocation now spends at most twice "
                            "the per-loop count squared of back-edges across every loop, so loops "
                            "nested one or two deep are untouched. "
                            "EDEN_NX2_LOOP_TOTAL_BUDGET=0 turns it off.")));
    body->addWidget(Item(QStringLiteral("wand"), tr("VRAM Usage Mode: Auto"),
                         tr("The new default uses the whole card on a discrete GPU with more than "
                            "6 GiB of VRAM, and keeps the conservative limits below that. An existing "
                            "config keeps the mode it stored, so pick Auto once to get it.")));
    body->addWidget(Item(QStringLiteral("sliders"), tr("Less work on the GPU thread"),
                         tr("A front macro outside an instance loop no longer queues a no-op finish "
                            "(about 1.4M a second), and the per-method fast-draw checks are a table "
                            "lookup now, about 7% less CPU per method: steadier frame times. "
                            "EDEN_NX2_FINISH_ONLY_IN_LOOP=0 restores the old finish.")));
    body->addWidget(Item(QStringLiteral("gamepad"), tr("Ocarina of Time: the pot room is playable"),
                         tr("The texture cache kept dead per-frame render targets in memory, so an "
                            "8 GB card ran out of VRAM, paged gigabytes to system memory and lost "
                            "the GPU device. It now frees them when memory is short: no crash, and "
                            "steadier frame times.")));
    body->addWidget(Item(QStringLiteral("wand"), tr("More games look right"),
                         tr("Mario Kart World's oversized lightmaps, Xenoblade Chronicles 2's "
                            "colour lookup volumes and BC7 textures now honour the Maxwell GOB "
                            "layout, Ocarina's effects no longer read a retired view, and "
                            "Pascal-era NVIDIA cards search global memory inline.")));
    body->addWidget(Item(QStringLiteral("reset"), tr("Switch 2 Edition and NUP games load"),
                         tr("The loader picks the matching Edition program, layers upgrade packs, "
                            "and boots a native update over a base packed without an executable.")));
    body->addWidget(Item(QStringLiteral("sliders"), tr("Lighter import, squarer library"),
                         tr("Importing another emulator now brings only saves and settings: the "
                            "compiled shader cache stays behind. Game images are drawn 1:1, cropped "
                            "to a square instead of stretched.")));
    body->addWidget(Item(QStringLiteral("gamepad"), tr("Same places as before"),
                         tr("Configure is in Emulation > Configure (Ctrl+,). Right-click a game "
                            "and choose Properties for its own settings. Help > What's New in "
                            "TuttiFrutti shows this again.")));
    auto* const scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(content);
    root->addWidget(scroll, 1);

    auto* const footer = new QWidget;
    footer->setObjectName(QStringLiteral("WhatsNewFooter"));
    footer->setAttribute(Qt::WA_StyledBackground);
    auto* const buttons = new QHBoxLayout(footer);
    buttons->setContentsMargins(20, 12, 20, 12);
    buttons->setSpacing(8);
    dont_show_again = new QCheckBox(tr("Don't show again"));
    dont_show_again->setChecked(!UISettings::values.show_whats_new.GetValue());
    buttons->addWidget(dont_show_again);
    buttons->addStretch(1);
    auto* const configure = new QPushButton(tr("Open Configure"));
    configure->setAutoDefault(false);
    connect(configure, &QPushButton::clicked, this, [this] {
        open_configure = true;
        accept();
    });
    buttons->addWidget(configure);
    auto* const got_it = new QPushButton(tr("Got it"));
    got_it->setDefault(true);
    connect(got_it, &QPushButton::clicked, this, &QDialog::accept);
    buttons->addWidget(got_it);
    root->addWidget(footer);

    ensurePolished();
    ConfigurationShared::FitToScreen(
        this, QSize(560, body->heightForWidth(560) + footer->sizeHint().height()));
}

WhatsNewDialog::~WhatsNewDialog() = default;

void WhatsNewDialog::done(int result) {
    UISettings::values.show_whats_new = !dont_show_again->isChecked();
    QDialog::done(result);
}
