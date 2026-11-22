/*  This file is part of the KDE project
    SPDX-FileCopyrightText: 1998, 1999 Michael Reiher <michael.reiher@gmx.de>
    SPDX-FileCopyrightText: 2007 David Faure <faure@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "konqframestatusbar.h"
#include "konqdebug.h"
#include "konqframe.h"
#include "konqview.h"

#include <KIconLoader>
#include <KSqueezedTextLabel>
#include <KLocalizedString>
#include <KActionCollection>

#include <QPainter>
#include <QLabel>
#include <QMenu>
#include <QProgressBar>
#include <QAction>
#include <QIcon>
#include <QMouseEvent>
#include <QBoxLayout>

static QPixmap statusBarIcon(const char *name)
{
    return KIconLoader::global()->loadIcon(QLatin1String(name),
                                           KIconLoader::User,
                                           KIconLoader::SizeSmall);
}

PixmapCheckBox::PixmapCheckBox(const char *checkedPixName, const char *uncheckedPixName, QWidget* parent) : QCheckBox(parent),
    m_checkedPixmap{statusBarIcon(checkedPixName)},
    m_uncheckedPixmap{statusBarIcon(uncheckedPixName)}
{
}

QSize PixmapCheckBox::sizeHint() const
{
    QSize size = m_checkedPixmap.size();
    // Add some room around the pixmap. Makes it a bit easier to click and
    // ensure it does not look crowded with styles which draw a frame
    // around statusbar items.
    size.rwidth() += 4;
    return size;
}

void PixmapCheckBox::paintEvent(QPaintEvent *)
{
    QPainter p(this);

    const QPixmap &pixmap = (isChecked() || isDown()) ? m_checkedPixmap : m_uncheckedPixmap;
    p.drawPixmap(
        (width() - pixmap.width()) / 2,
        (height() - pixmap.height()) / 2,
        pixmap);
}

KonqFrameStatusBar::KonqFrameStatusBar(KonqFrame *_parent)
    : QStatusBar(_parent),
      m_pParentKonqFrame(_parent),
      m_checkBoxFrame{createCheckBoxFrame()},
      m_pStatusLabel(nullptr)
{
    setSizeGripEnabled(false);

    m_led = new QLabel(this);
    m_led->setAlignment(Qt::AlignCenter);
    m_led->setSizePolicy(QSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed));
    addWidget(m_led, 0);   // led (active view indicator)
    m_led->hide();

    // TODO re-enable squeezing
    //m_pStatusLabel = new KSqueezedTextLabel( this );
    m_pStatusLabel = new KonqStatusBarMessageLabel(this);
    m_pStatusLabel->installEventFilter(this);
    addWidget(m_pStatusLabel, 1 /*stretch*/);   // status label

    m_pLinkedViewCheckBox = createCheckBox("indicator_link", "indicator_connect_unlinked", i18nc("@info:tooltip Toggling the check box links this view to another view",
                                                                      "Link this view to another one"),
                                        i18nc("@info:whatsthis", "Checking this box on at least two views sets those views as 'linked'. "
                                        "Then, when you change directories in one view, the other views "
                                        "linked with it will automatically update to show the current directory. "
                                        "This is especially useful with different types of views, such as a "
                                        "directory tree with an icon view or detailed view, and possibly a "
                                        "terminal emulator window."), QStringLiteral("m_pLinkedViewCheckBox"));
    connect(m_pLinkedViewCheckBox, &PixmapCheckBox::toggled, this, &KonqFrameStatusBar::linkedViewClicked);

    m_lockedViewCheckBox = createCheckBox("indicator_lock", "indicator_lock_unlocked", i18nc("@info:tooltip Toggling the check box prevents the view from navigating away from the current URL",
                                                                  "Lock this view to the current location"),
                                        i18nc("@info:whatsThis", "Checking this box prevents the view from navigating away from the current location. "
                                        "Attempting to navigate to another location will cause the new location to be opened in a "
                                        "linked view or in a new tab if there are no linked views"), QStringLiteral("m_pLinkedViewCheckBox"));
    addPermanentWidget(m_lockedViewCheckBox, 0);
    connect(m_lockedViewCheckBox, &PixmapCheckBox::toggled, this, &KonqFrameStatusBar::lockedViewClicked);

    m_checkBoxFrame->layout()->addWidget(m_lockedViewCheckBox);
    m_checkBoxFrame->layout()->addWidget(m_pLinkedViewCheckBox);
    addPermanentWidget(m_checkBoxFrame, 0);

    m_progressBar = new QProgressBar(this);
    m_progressBar->setFormat(i18nc("%p is the percent value, % is the percent sign", "%p%"));
    // Minimum width of QProgressBar::sizeHint depends on PM_ProgressBarChunkWidth which doesn't make sense;
    // we don't want chunking but we want a reasonably-sized progressbar :)
    m_progressBar->setMinimumWidth(150);
    m_progressBar->setMaximumHeight(fontMetrics().height());
    m_progressBar->hide();
    addPermanentWidget(m_progressBar, 0);

    installEventFilter(this);
}

KonqFrameStatusBar::~KonqFrameStatusBar()
{
}

QFrame* KonqFrameStatusBar::createCheckBoxFrame()
{
    QFrame *frm = new QFrame(this);
    frm->setFrameShadow(QFrame::Sunken);
    frm->setFrameShape(QFrame::Panel);
    frm->setSizePolicy({QSizePolicy::Expanding, QSizePolicy::Fixed});

    QHBoxLayout *l = new QHBoxLayout(frm);
    l->setContentsMargins(1, 1, 1, 1);
    l->setSpacing(l->spacing() / 2.0);
    frm->setLayout(l);

    return frm;
}

PixmapCheckBox * KonqFrameStatusBar::createCheckBox(const char* checkedPixmapName, const char* unCheckedPixmapName, const QString &toolTip, const QString &whatsThis, const QString &objName)
{
    PixmapCheckBox *chkBox = new PixmapCheckBox(checkedPixmapName, unCheckedPixmapName, this);
    chkBox->setObjectName(objName);
    chkBox->setFocusPolicy(Qt::NoFocus);
    chkBox->setSizePolicy(QSizePolicy(QSizePolicy::Fixed, QSizePolicy::Minimum));
    chkBox->setToolTip(toolTip);
    chkBox->setWhatsThis(whatsThis);
    return chkBox;
}

// I don't think this code _ever_ gets called!
// I don't want to remove it, though.  :-)
void KonqFrameStatusBar::mousePressEvent(QMouseEvent *event)
{
    QWidget::mousePressEvent(event);
    if (!m_pParentKonqFrame->childView()->isPassiveMode()) {
        emit clicked();
        update();
    }

    //Blocks menu of custom status bar entries
    //if (event->button()==RightButton)
    //   splitFrameMenu();
}

void KonqFrameStatusBar::splitFrameMenu()
{
    KonqMainWindow *mw = m_pParentKonqFrame->childView()->mainWindow();

    // We have to ship the remove view action ourselves,
    // since this may not be the active view (passive view)
    QAction actRemoveView(QIcon::fromTheme(QStringLiteral("view-close")), i18n("Close View"), nullptr);
    actRemoveView.setObjectName(QStringLiteral("removethisview"));
    connect(&actRemoveView, &QAction::triggered, m_pParentKonqFrame, &KonqFrame::slotRemoveView, Qt::QueuedConnection);
    actRemoveView.setEnabled(mw->mainViewsCount() > 1 || m_pParentKonqFrame->childView()->isToggleView() || m_pParentKonqFrame->childView()->isPassiveMode());

    // For the rest, we borrow them from the main window
    // ###### might be not right for passive views !
    KActionCollection *actionColl = mw->actionCollection();

    QMenu menu;

    menu.addAction(actionColl->action(QStringLiteral("splitviewh")));
    menu.addAction(actionColl->action(QStringLiteral("splitviewv")));
    menu.addSeparator();
    menu.addAction(actionColl->action(QStringLiteral("lock")));
    menu.addAction(&actRemoveView);

    menu.exec(QCursor::pos());
}

bool KonqFrameStatusBar::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_pStatusLabel && e->type() == QEvent::MouseButtonPress) {
        emit clicked();
        update();
        if (static_cast<QMouseEvent *>(e)->button() == Qt::RightButton) {
            splitFrameMenu();
        }
        return true;
    } else if (o == this && e->type() == QEvent::ApplicationPaletteChange) {
        //unsetPalette();
        setPalette(QPalette());
        updateActiveStatus();
        return true;
    }

    return QStatusBar::eventFilter(o, e);
}

void KonqFrameStatusBar::message(const QString &msg)
{
    // We don't use the message()/clear() mechanism of QStatusBar because
    // it really looks ugly (the label border goes away, the active-view indicator
    // is hidden...)
    QString saveMsg = m_savedMessage;
    slotDisplayStatusText(msg);
    m_savedMessage = saveMsg;
}

void KonqFrameStatusBar::slotDisplayStatusText(const QString &text)
{
    //qCDebug(KONQUEROR_LOG) << text;
    m_pStatusLabel->setMessage(text, KonqStatusBarMessageLabel::Default);
    m_savedMessage = text;
}

// ### TODO: was also used in kde3 for the signals from kactioncollection...
void KonqFrameStatusBar::slotClear()
{
    slotDisplayStatusText(m_savedMessage);
}

void KonqFrameStatusBar::slotLoadingProgress(int percent)
{
    if (percent == -1 || percent == 100) { // hide on error and on success
        m_progressBar->hide();
    } else {
        m_progressBar->show();
    }

    m_progressBar->setValue(percent);
}

void KonqFrameStatusBar::slotSpeedProgress(int bytesPerSecond)
{
    QString sizeStr;

    if (bytesPerSecond > 0) {
        sizeStr = i18n("%1/s", KIO::convertSize(bytesPerSecond));
    } else {
        sizeStr = i18n("Stalled");
    }

    slotDisplayStatusText(sizeStr);   // let's share the same label...
}

void KonqFrameStatusBar::slotConnectToNewView(KonqView *, KParts::ReadOnlyPart *, KParts::ReadOnlyPart *newOne)
{
    if (newOne) {
        connect(newOne, SIGNAL(setStatusBarText(QString)), this, SLOT(slotDisplayStatusText(QString)));
    }
    slotDisplayStatusText(QString());
}

void KonqFrameStatusBar::showActiveViewIndicator(bool b)
{
    m_led->setVisible(b);
    updateActiveStatus();
}

void KonqFrameStatusBar::showLinkedViewIndicator(bool b)
{
    m_pLinkedViewCheckBox->setVisible(b);
}

void KonqFrameStatusBar::setLinkedView(bool b)
{
    m_pLinkedViewCheckBox->blockSignals(true);
    m_pLinkedViewCheckBox->setChecked(b);
    m_pLinkedViewCheckBox->blockSignals(false);
}

void KonqFrameStatusBar::setLockedView(bool locked)
{
    if (locked != m_lockedViewCheckBox->isChecked()) {
        m_lockedViewCheckBox->setChecked(locked);
    }
}

void KonqFrameStatusBar::updateActiveStatus()
{
    if (m_led->isHidden()) {
        //unsetPalette();
        setPalette(QPalette());
        return;
    }

    bool hasFocus = m_pParentKonqFrame->isActivePart();

    const QColor midLight = palette().midlight().color();
    const QColor Mid = palette().mid().color();
    QPalette palette;
    palette.setColor(backgroundRole(), hasFocus ? midLight : Mid);
    setPalette(palette);

    static QPixmap indicator_viewactive(statusBarIcon("indicator_viewactive"));
    static QPixmap indicator_empty(statusBarIcon("indicator_empty"));
    m_led->setPixmap(hasFocus ? indicator_viewactive : indicator_empty);
}

void KonqFrameStatusBar::setMessage(const QString &msg, KonqStatusBarMessageLabel::Type type)
{
    m_pStatusLabel->setMessage(msg, type);
}

