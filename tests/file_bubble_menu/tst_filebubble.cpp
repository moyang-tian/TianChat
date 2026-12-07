#include <QtTest>
#include <QAction>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QDesktopServices>
#include <QFile>
#include <QFileDialog>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QProgressBar>
#include <QLabel>
#include <QAbstractButton>
#include <QTemporaryDir>
#include "filebubble.h"
#include "filesavepaths.h"

class TestFileBubble : public FileBubble
{
public:
    TestFileBubble() : FileBubble(preview(), ChatRole::Self, 100) {}
    using FileBubble::populateContextMenu;
    static QPixmap preview() {
        QPixmap pix(120, 70);
        pix.fill(Qt::blue);
        return pix;
    }
};

class FileBubbleMenuTest : public QObject
{
    Q_OBJECT
    QList<QUrl> openedUrls;

    static std::shared_ptr<MsgInfo> message(const QString &path,
                                           TransferType type,
                                           TransferState state) {
        auto msg = std::make_shared<MsgInfo>(MsgType::FILE_MSG, path,
            TestFileBubble::preview(), QStringLiteral("cache.txt"), 100, "",
            QStringLiteral("原始文件名.txt"));
        msg->_transfer_type = type;
        msg->_transfer_state = state;
        return msg;
    }

    static QAction *action(QMenu &menu, const QString &text) {
        for (auto *item : menu.actions())
            if (item->text() == text) return item;
        return nullptr;
    }

    static bool writeFile(const QString &path) {
        QFile file(path);
        return file.open(QIODevice::WriteOnly) && file.write("sample") == 6;
    }

private slots:
    void failedStatusRestoresFromMessage_data() {
        QTest::addColumn<int>("direction");
        QTest::newRow("upload") << int(TransferType::Upload);
        QTest::newRow("download") << int(TransferType::Download);
    }

    void failedStatusRestoresFromMessage() {
        QFETCH(int, direction);
        auto msg = message("unused", TransferType(direction), TransferState::Failed);
        // Recreate the widget with the same task, as when returning to a conversation.
        for (int pass = 0; pass < 2; ++pass) {
            TestFileBubble bubble;
            bubble.setMsgInfo(msg);
            bubble.show();
            QCoreApplication::processEvents();
            auto *status = bubble.findChild<QLabel *>("transferStatusLabel");
            QVERIFY2(status, "Failed transfer needs a persistent status label");
            QVERIFY(status->isVisible());
            QCOMPARE(status->text(), QStringLiteral("传输失败，点击重试"));
            QVERIFY(bubble.findChild<QProgressBar *>()->isHidden());
            QVERIFY(bubble.rect().contains(QRect(status->mapTo(&bubble, QPoint()), status->size())));
        }
    }

    void failedStatusClearsWhenStateChanges_data() {
        QTest::addColumn<int>("nextState");
        QTest::newRow("none") << int(TransferState::None);
        QTest::newRow("uploading") << int(TransferState::Uploading);
        QTest::newRow("downloading") << int(TransferState::Downloading);
        QTest::newRow("paused") << int(TransferState::Paused);
        QTest::newRow("completed") << int(TransferState::Completed);
    }

    void failedStatusClearsWhenStateChanges() {
        QFETCH(int, nextState);
        TestFileBubble bubble;
        bubble.setMsgInfo(message("unused", TransferType::Download, TransferState::Failed));
        bubble.show();
        auto *status = bubble.findChild<QLabel *>("transferStatusLabel");
        QVERIFY(status);
        QVERIFY(status->isVisible());
        bubble.setState(TransferState(nextState));
        QVERIFY(status->isHidden());
        QVERIFY(status->text().isEmpty());
        bubble.setState(TransferState::Failed);
        QCoreApplication::processEvents();
        QVERIFY(status->isVisible());
        QVERIFY(bubble.rect().contains(QRect(status->mapTo(&bubble, QPoint()), status->size())));
    }

    void resumingClearsFailureStatus_data() {
        failedStatusRestoresFromMessage_data();
    }

    void resumingClearsFailureStatus() {
        QFETCH(int, direction);
        TestFileBubble bubble;
        auto msg = message("unused", TransferType(direction), TransferState::Failed);
        bubble.setMsgInfo(msg);
        bubble.show();
        auto *status = bubble.findChild<QLabel *>("transferStatusLabel");
        QVERIFY(status);
        bubble.resumeState();
        QVERIFY(status->isHidden());
        QVERIFY(bubble.findChild<QProgressBar *>()->isVisible());
        QCOMPARE(bubble.state(), direction == int(TransferType::Upload)
            ? TransferState::Uploading : TransferState::Downloading);
        QCOMPARE(msg->_transfer_state, bubble.state());
    }

    void failedStatusFitsAfterPreviewResize() {
        TestFileBubble bubble;
        bubble.setMsgInfo(message("unused", TransferType::Download, TransferState::None));
        bubble.show();
        QCoreApplication::processEvents();
        const int ordinaryHeight = bubble.height();
        bubble.setState(TransferState::Failed);
        auto *status = bubble.findChild<QLabel *>("transferStatusLabel");
        QVERIFY(status);
        QVERIFY(bubble.height() > ordinaryHeight);
        // A portrait preview is narrower after KeepAspectRatio scaling to 160x90.
        QPixmap small(30, 90);
        small.fill(Qt::blue);
        bubble.setPreviewPixmap(small);
        QCoreApplication::processEvents();
        auto *preview = bubble.findChild<ClickableLabel *>();
        QCOMPARE(status->width(), preview->width());
        QVERIFY(status->height() >= status->heightForWidth(status->width()));
        QVERIFY(status->mapTo(&bubble, QPoint()).y()
            >= preview->mapTo(&bubble, QPoint(0, preview->height())).y());
        QVERIFY(bubble.rect().contains(QRect(status->mapTo(&bubble, QPoint()), status->size())));
        const int failedHeight = bubble.height();
        bubble.setState(TransferState::None);
        QCoreApplication::processEvents();
        QVERIFY(status->isHidden());
        QVERIFY(bubble.height() < failedHeight);
    }

    void suggestedSavePath_data() {
        QTest::addColumn<QString>("downloads");
        QTest::addColumn<QString>("home");
        QTest::addColumn<QString>("original");
        QTest::addColumn<QString>("unique");
        QTest::addColumn<QString>("expected");
        QTest::newRow("download-directory") << QStringLiteral("D:/Downloads") << QStringLiteral("D:/Home")
            << QStringLiteral("报告.txt") << QStringLiteral("cache.txt") << QStringLiteral("D:/Downloads/报告.txt");
        QTest::newRow("fallback-home") << QStringLiteral("") << QStringLiteral("D:/Home")
            << QStringLiteral("报告.txt") << QStringLiteral("cache.txt") << QStringLiteral("D:/Home/报告.txt");
        QTest::newRow("both-directories-empty") << QStringLiteral("") << QStringLiteral("")
            << QStringLiteral("report.txt") << QStringLiteral("cache.txt") << QStringLiteral("");
        QTest::newRow("fallback-filename") << QStringLiteral("D:/Downloads") << QStringLiteral("D:/Home")
            << QStringLiteral("") << QStringLiteral("cache.txt") << QStringLiteral("D:/Downloads/cache.txt");
        QTest::newRow("both-names-empty") << QStringLiteral("D:/Downloads") << QStringLiteral("D:/Home")
            << QStringLiteral("") << QStringLiteral("") << QStringLiteral("");
        QTest::newRow("filename-only") << QStringLiteral("D:/Downloads") << QStringLiteral("D:/Home")
            << QStringLiteral("old/sub/report.txt") << QStringLiteral("cache.txt") << QStringLiteral("D:/Downloads/report.txt");
    }

    void suggestedSavePath() {
        QFETCH(QString, downloads); QFETCH(QString, home);
        QFETCH(QString, original); QFETCH(QString, unique); QFETCH(QString, expected);
        QCOMPARE(FileSavePaths::suggestedPath(downloads, home, original, unique), expected);
    }

    void saveAsExportsOrCancels_data() {
        QTest::addColumn<int>("mode");
        QTest::newRow("download-original-name") << 0;
        QTest::newRow("upload-source") << 1;
        QTest::newRow("history-cache") << 2;
        QTest::newRow("cancel") << 3;
        QTest::newRow("overwrite") << 4;
        QTest::newRow("source-removed-during-dialog") << 5;
        QTest::newRow("same-source-preserved") << 6;
        QTest::newRow("target-open-error") << 7;
    }

    void saveAsExportsOrCancels() {
        QFETCH(int, mode);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString source = dir.filePath("cache.txt");
        const QString target = dir.filePath(QStringLiteral("导出 文件.txt"));
        QByteArray content(2 * 1024 * 1024 + 13, 'x');
        content[1024 * 1024] = '\0';
        { QFile file(source); QVERIFY(file.open(QIODevice::WriteOnly));
          QCOMPARE(file.write(content), content.size()); }
        if (mode == 4 || mode == 5) {
            QFile file(target); QVERIFY(file.open(QIODevice::WriteOnly));
            QCOMPARE(file.write("keep-old"), 8);
        }
        TestFileBubble bubble;
        auto msg = message(mode == 1 ? source : dir.path(),
            mode == 1 ? TransferType::Upload : TransferType::Download,
            mode == 2 ? TransferState::None : TransferState::Completed);
        bubble.setMsgInfo(msg);
        QMenu menu;
        bubble.populateContextMenu(menu);
        auto *save = action(menu, QStringLiteral("另存为"));
        QVERIFY2(save, "Missing Save As menu action");
        QVERIFY(save->isEnabled());
        bool sawPicker = false;
        QString suggestedName;
        QStringList messages;
        QTimer driver;
        connect(&driver, &QTimer::timeout, this, [&]() {
            if (auto *picker = qobject_cast<QFileDialog *>(QApplication::activeModalWidget())) {
                if (!sawPicker) {
                    sawPicker = true;
                    suggestedName = QFileInfo(picker->selectedFiles().value(0)).fileName();
                    if (mode == 5) QFile::remove(source);
                    if (mode == 3) { picker->reject(); return; }
                    picker->setDirectory(dir.path());
                    picker->selectFile(mode == 6 ? source : mode == 7
                        ? dir.filePath("missing/sub/export.txt") : target);
                    // Only the target-open-error case bypasses the dialog's validation,
                    // so production file I/O must report the invalid destination itself.
                    if (mode == 7) {
                        static_cast<QDialog *>(picker)->done(QDialog::Accepted);
                        return;
                    }
                }
                // accept() may enter a nested overwrite-confirmation event loop.
                // A timer cannot emit its own timeout recursively while this callback
                // is still running, so schedule a separate callback for that dialog.
                QTimer::singleShot(0, this, []() {
                    if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                        if (auto *yes = box->button(QMessageBox::Yes)) yes->click();
                    }
                });
                QMetaObject::invokeMethod(picker, "accept", Qt::DirectConnection);
            } else if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                messages.append(box->text());
                if (box->standardButtons().testFlag(QMessageBox::Yes))
                    box->button(QMessageBox::Yes)->click();
                else box->accept();
            }
        });
        driver.start(10);
        save->trigger();
        driver.stop();
        QVERIFY(sawPicker);
        QCOMPARE(suggestedName, QStringLiteral("原始文件名.txt"));
        if (mode == 3) {
            QVERIFY(!QFileInfo::exists(target));
            QVERIFY(messages.isEmpty());
        } else if (mode == 6 || mode == 7) {
            QVERIFY(!QFileInfo::exists(target));
            QVERIFY(!messages.isEmpty());
        } else {
            QFile saved(target); QVERIFY(saved.open(QIODevice::ReadOnly));
            QCOMPARE(saved.readAll(), mode == 5 ? QByteArray("keep-old") : content);
            QVERIFY(!messages.isEmpty());
        }
        if (mode != 5) {
            QFile original(source); QVERIFY(original.open(QIODevice::ReadOnly));
            QCOMPARE(original.readAll(), content);
        }
    }

    void recordUrl(const QUrl &url) { openedUrls.append(url); }

    void init() {
        openedUrls.clear();
        QDesktopServices::setUrlHandler("file", this, "recordUrl");
    }

    void cleanup() {
        QDesktopServices::unsetUrlHandler("file");
        for (auto *widget : QApplication::topLevelWidgets())
            if (auto *menu = qobject_cast<QMenu *>(widget)) menu->close();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }

    void opensCorrectFileAndFolder_data() {
        QTest::addColumn<int>("direction");
        QTest::addColumn<int>("state");
        QTest::newRow("upload-source") << int(TransferType::Upload) << int(TransferState::Completed);
        QTest::newRow("download-cache") << int(TransferType::Download) << int(TransferState::Completed);
        QTest::newRow("historical-cache") << int(TransferType::Download) << int(TransferState::None);
    }

    void opensCorrectFileAndFolder() {
        QFETCH(int, direction);
        QFETCH(int, state);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto type = TransferType(direction);
        const QString filePath = dir.filePath(type == TransferType::Upload
            ? QStringLiteral("原始 文件.txt") : QStringLiteral("cache.txt"));
        QVERIFY(writeFile(filePath));
        TestFileBubble bubble;
        bubble.setMsgInfo(message(type == TransferType::Download ? dir.path() : filePath,
                                 type, TransferState(state)));
        QMenu menu;
        bubble.populateContextMenu(menu);
        auto *open = action(menu, QStringLiteral("打开文件"));
        auto *folder = action(menu, QStringLiteral("打开所在文件夹"));
        QVERIFY2(open, "Missing open-file menu action");
        QVERIFY2(folder, "Missing open-folder menu action");
        QVERIFY(open->isEnabled());
        QVERIFY(folder->isEnabled());
        open->trigger();
        folder->trigger();
        QCOMPARE(openedUrls, QList<QUrl>({QUrl::fromLocalFile(filePath),
                                        QUrl::fromLocalFile(dir.path())}));
    }

    void incompleteOrMissingFileCannotOpen_data() {
        QTest::addColumn<int>("state");
        QTest::addColumn<bool>("exists");
        QTest::newRow("downloading-partial") << int(TransferState::Downloading) << true;
        QTest::newRow("uploading") << int(TransferState::Uploading) << true;
        QTest::newRow("paused") << int(TransferState::Paused) << true;
        QTest::newRow("failed") << int(TransferState::Failed) << true;
        QTest::newRow("missing-completed") << int(TransferState::Completed) << false;
        QTest::newRow("missing-history") << int(TransferState::None) << false;
    }

    void incompleteOrMissingFileCannotOpen() {
        QFETCH(int, state);
        QFETCH(bool, exists);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        if (exists) QVERIFY(writeFile(dir.filePath("cache.txt")));
        TestFileBubble bubble;
        bubble.setMsgInfo(message(dir.path(), TransferType::Download, TransferState(state)));
        QMenu menu;
        bubble.populateContextMenu(menu);
        auto *open = action(menu, QStringLiteral("打开文件"));
        auto *folder = action(menu, QStringLiteral("打开所在文件夹"));
        auto *save = action(menu, QStringLiteral("另存为"));
        QVERIFY(open);
        QVERIFY(folder);
        QVERIFY(save);
        QVERIFY(!open->isEnabled());
        QVERIFY(!folder->isEnabled());
        QVERIFY(!save->isEnabled());
        QVERIFY(openedUrls.isEmpty());
    }

    void copyNameUsesOriginalAndFallsBackToUnique() {
        TestFileBubble bubble;
        auto msg = message("", TransferType::Download, TransferState::None);
        bubble.setMsgInfo(msg);
        QMenu menu;
        bubble.populateContextMenu(menu);
        auto *copy = action(menu, QStringLiteral("复制文件名"));
        QVERIFY(copy);
        copy->trigger();
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("原始文件名.txt"));
        msg->_origin_name.clear();
        QMenu fallback;
        bubble.populateContextMenu(fallback);
        auto *fallbackCopy = action(fallback, QStringLiteral("复制文件名"));
        QVERIFY(fallbackCopy);
        fallbackCopy->trigger();
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("cache.txt"));
    }

    void unboundBubbleHasNoActions() {
        TestFileBubble bubble;
        QMenu menu;
        bubble.populateContextMenu(menu);
        QVERIFY(menu.isEmpty());
    }

    void emptyPathCannotOpenCurrentDirectory() {
        TestFileBubble bubble;
        auto msg = message("", TransferType::Download, TransferState::Completed);
        bubble.setMsgInfo(msg);
        QMenu menu;
        bubble.populateContextMenu(menu);
        auto *open = action(menu, QStringLiteral("打开文件"));
        QVERIFY(open);
        QVERIFY(!open->isEnabled());
    }

    void menuReturnsImmediatelyAndIsDestroyedWithBubble() {
        auto bubble = std::make_unique<TestFileBubble>();
        bubble->setMsgInfo(message("unused", TransferType::Download, TransferState::None));
        bool enteredNestedEventLoop = false;
        QTimer safety;
        safety.setSingleShot(true);
        connect(&safety, &QTimer::timeout, this, [&]() {
            enteredNestedEventLoop = true;
            if (auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget()))
                menu->close();
        });
        safety.start(0);
        QContextMenuEvent event(QContextMenuEvent::Mouse, QPoint(1, 1), QPoint(30, 30));
        QApplication::sendEvent(bubble.get(), &event);
        safety.stop();
        QVERIFY2(!enteredNestedEventLoop, "Menu entered a nested event loop instead of returning");
        QPointer<QMenu> menu = bubble->findChild<QMenu *>();
        QVERIFY(menu);
        QVERIFY(menu->isVisible());
        bubble.reset();
        QVERIFY(menu.isNull());
    }

    void staleActionRechecksTransferState() {
        QTemporaryDir dir;
        QVERIFY(writeFile(dir.filePath("cache.txt")));
        TestFileBubble bubble;
        bubble.setMsgInfo(message(dir.path(), TransferType::Download, TransferState::Completed));
        QMenu menu;
        bubble.populateContextMenu(menu);
        auto *open = action(menu, QStringLiteral("打开文件"));
        QVERIFY(open);
        QVERIFY(open->isEnabled());
        bubble.setState(TransferState::Downloading);
        open->trigger();
        QVERIFY(openedUrls.isEmpty());
    }

    void staleActionReportsRemovedFile() {
        QTemporaryDir dir;
        const QString path = dir.filePath("cache.txt");
        QVERIFY(writeFile(path));
        TestFileBubble bubble;
        bubble.setMsgInfo(message(dir.path(), TransferType::Download, TransferState::Completed));
        QMenu menu;
        bubble.populateContextMenu(menu);
        auto *open = action(menu, QStringLiteral("打开文件"));
        QVERIFY(open);
        QVERIFY(QFile::remove(path));
        bool warningShown = false;
        QTimer closer;
        connect(&closer, &QTimer::timeout, this, [&]() {
            if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                warningShown = true;
                box->accept();
            }
        });
        closer.start(10);
        open->trigger();
        QVERIFY(warningShown);
        QVERIFY(openedUrls.isEmpty());
    }

    void leftClickStillPausesAndResumes() {
        TestFileBubble bubble;
        auto msg = message("unused", TransferType::Download, TransferState::Downloading);
        bubble.setMsgInfo(msg);
        auto *preview = bubble.findChild<ClickableLabel *>();
        QVERIFY(preview);
        QSignalSpy paused(&bubble, &FileBubble::pauseRequested);
        QSignalSpy resumed(&bubble, &FileBubble::resumeRequested);
        QTest::mouseClick(preview, Qt::RightButton);
        QCOMPARE(paused.size(), 0);
        QCOMPARE(bubble.state(), TransferState::Downloading);
        QTest::mouseClick(preview, Qt::LeftButton);
        QCOMPARE(bubble.state(), TransferState::Paused);
        QCOMPARE(paused.size(), 1);
        QCOMPARE(paused.at(0).at(0).toString(), QStringLiteral("cache.txt"));
        QCOMPARE(qvariant_cast<TransferType>(paused.at(0).at(1)), TransferType::Download);
        QTest::mouseClick(preview, Qt::LeftButton);
        QCOMPARE(bubble.state(), TransferState::Downloading);
        QCOMPARE(resumed.size(), 1);
        bubble.setState(TransferState::Failed);
        QTest::mouseClick(preview, Qt::LeftButton);
        QCOMPARE(resumed.size(), 2);
    }

    void contextMenuReachesPreviewProgressAndFrame() {
        TestFileBubble bubble;
        bubble.setMsgInfo(message("unused", TransferType::Download, TransferState::Downloading));
        bubble.show();
        QCoreApplication::processEvents();
        QList<QWidget *> targets{bubble.findChild<ClickableLabel *>(),
            bubble.findChild<QProgressBar *>(), &bubble};
        QSignalSpy paused(&bubble, &FileBubble::pauseRequested);
        for (auto *target : targets) {
            QVERIFY(target);
            bool shown = false;
            QTimer::singleShot(0, this, [&]() {
                if (auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget())) {
                    shown = action(*menu, QStringLiteral("复制文件名")) != nullptr;
                    menu->close();
                }
            });
            QContextMenuEvent event(QContextMenuEvent::Mouse, QPoint(1, 1),
                                    target->mapToGlobal(QPoint(1, 1)));
            QApplication::sendEvent(target, &event);
            QCoreApplication::processEvents();
            QVERIFY2(shown, qPrintable(target->metaObject()->className()));
            QCOMPARE(bubble.state(), TransferState::Downloading);
            QCOMPARE(paused.size(), 0);
        }
    }
};

int main(int argc, char **argv) {
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc, argv);
    FileBubbleMenuTest tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "tst_filebubble.moc"
