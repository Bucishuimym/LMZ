#include "mainwindow.h"

#include "LMZ.h"

#include <QApplication>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QStatusBar>
#include <QStringList>
#include <QTextCursor>
#include <QTextEdit>
#include <QThread>
#include <QVBoxLayout>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace {

// 颜色体系：阶段=青，频率数据=浅灰，编码=紫，标题=橙，成功=绿，失败=红
constexpr char kColorAccent[] = "#ffb74d";
constexpr char kColorPhase[]  = "#4dd0e1";
constexpr char kColorFreq[]   = "#cfd8dc";
constexpr char kColorCode[]   = "#ce93d8";
constexpr char kColorOk[]     = "#81c784";
constexpr char kColorErr[]    = "#e57373";
constexpr char kColorInfo[]   = "#90a4ae";

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(tr("LMZ 哈夫曼压缩工具"));

    auto *central = new QWidget(this);
    setCentralWidget(central);
    auto *mainLayout = new QVBoxLayout(central);

    // ---- 文件选择 ----
    auto *fileGroup = new QGroupBox(tr("文件"), central);
    auto *fileLayout = new QGridLayout(fileGroup);

    auto *inputLabel = new QLabel(tr("输入文件:"), fileGroup);
    m_inputEdit = new QLineEdit(fileGroup);
    m_inputEdit->setPlaceholderText(tr("选择要压缩/解压的文件"));
    auto *inputButton = new QPushButton(tr("浏览..."), fileGroup);

    auto *outputLabel = new QLabel(tr("输出文件:"), fileGroup);
    m_outputEdit = new QLineEdit(fileGroup);
    m_outputEdit->setPlaceholderText(tr("留空则自动生成"));
    auto *outputButton = new QPushButton(tr("浏览..."), fileGroup);

    fileLayout->addWidget(inputLabel, 0, 0);
    fileLayout->addWidget(m_inputEdit, 0, 1);
    fileLayout->addWidget(inputButton, 0, 2);
    fileLayout->addWidget(outputLabel, 1, 0);
    fileLayout->addWidget(m_outputEdit, 1, 1);
    fileLayout->addWidget(outputButton, 1, 2);
    fileLayout->setColumnStretch(1, 1);

    // ---- 操作 ----
    auto *opGroup = new QGroupBox(tr("操作"), central);
    auto *opLayout = new QHBoxLayout(opGroup);
    m_compressButton = new QPushButton(tr("压缩"), opGroup);
    m_decompressButton = new QPushButton(tr("解压"), opGroup);
    opLayout->addWidget(m_compressButton);
    opLayout->addWidget(m_decompressButton);

    // ---- 进度条 ----
    m_progressBar = new QProgressBar(central);
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(0);
    m_progressBar->setTextVisible(false);

    // ---- 日志 ----
    auto *logGroup = new QGroupBox(tr("日志"), central);
    auto *logLayout = new QVBoxLayout(logGroup);
    m_logEdit = new QTextEdit(logGroup);
    m_logEdit->setReadOnly(true);
    m_logEdit->setAcceptRichText(true);
    m_logEdit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_logEdit->document()->setMaximumBlockCount(3000);
    logLayout->addWidget(m_logEdit);

    mainLayout->addWidget(fileGroup);
    mainLayout->addWidget(opGroup);
    mainLayout->addWidget(m_progressBar);
    mainLayout->addWidget(logGroup, 1);

    // ---- 菜单 ----
    auto *fileMenu = menuBar()->addMenu(tr("文件(&F)"));
    QAction *quitAction = fileMenu->addAction(tr("退出(&Q)"));
    quitAction->setShortcut(QKeySequence::Quit);
    connect(quitAction, &QAction::triggered, this, &QWidget::close);

    auto *helpMenu = menuBar()->addMenu(tr("帮助(&H)"));
    QAction *aboutAction = helpMenu->addAction(tr("关于(&A)"));
    connect(aboutAction, &QAction::triggered, this, [this]() {
        QMessageBox::about(this, tr("关于 LMZ"),
                           tr("<b>LMZ</b> 哈夫曼压缩工具<br>"
                              "基于静态哈夫曼编码的文件压缩与解压。"));
    });

    // ---- 信号 ----
    connect(inputButton, &QPushButton::clicked, this, &MainWindow::chooseInput);
    connect(outputButton, &QPushButton::clicked, this, &MainWindow::chooseOutput);
    connect(m_compressButton, &QPushButton::clicked, this, &MainWindow::runCompress);
    connect(m_decompressButton, &QPushButton::clicked, this, &MainWindow::runDecompress);

    statusBar()->showMessage(tr("就绪"));
    resize(720, 560);
}

void MainWindow::chooseInput()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("选择输入文件"));
    if (!path.isEmpty())
        m_inputEdit->setText(path);
}

void MainWindow::chooseOutput()
{
    const QString path = QFileDialog::getSaveFileName(this, tr("选择输出文件"));
    if (!path.isEmpty())
        m_outputEdit->setText(path);
}

void MainWindow::runCompress()
{
    runOperation(true);
}

void MainWindow::runDecompress()
{
    runOperation(false);
}

void MainWindow::logHtml(const QString &html)
{
    QTextCursor cursor = m_logEdit->textCursor();
    cursor.movePosition(QTextCursor::End);
    cursor.insertHtml(html);
    cursor.insertHtml(QStringLiteral("<br>"));
    m_logEdit->setTextCursor(cursor);
    m_logEdit->ensureCursorVisible();
}

void MainWindow::log(const QString &msg, const QString &color)
{
    if (color.isEmpty()) {
        logHtml(msg.toHtmlEscaped());
    } else {
        logHtml(QStringLiteral("<span style=\"color:%1;\">%2</span>")
                    .arg(color, msg.toHtmlEscaped()));
    }
}

// 打一行 -> 刷新 -> 睡一会儿 -> 下一行；用省略号制造动态感
void MainWindow::animatePhase(const QString &base, const QString &color)
{
    for (int i = 1; i <= 3; ++i) {
        log(base + QString(i, QLatin1Char('.')), color);
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        QThread::msleep(90);
    }
}

void MainWindow::showHuffmanInfo(const lmz::HuffmanInfo &info, bool compressMode)
{
    // 第一步：频率表
    log(compressMode ? tr("统计字节频率") : tr("解析频率表"), kColorPhase);

    std::vector<std::pair<int, huftre::Count>> freqItems;
    for (int i = 0; i < 256; ++i) {
        if (info.freq[i] > 0)
            freqItems.emplace_back(i, info.freq[i]);
    }

    if (freqItems.empty()) {
        log(tr("  （空）"), kColorFreq);
    } else {
        const int n = static_cast<int>(freqItems.size());
        int idx = 0;
        for (const auto &p : freqItems) {
            const QString hex = QString::number(p.first, 16).toUpper().rightJustified(2, '0');
            log(tr("  Byte 0x%1  ->  %2 次").arg(hex).arg(p.second), kColorFreq);
            ++idx;
            m_progressBar->setValue(30 + idx * 30 / n);
            QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
            QThread::msleep(8);
        }
    }

    // 第二步：哈夫曼编码
    log(compressMode ? tr("生成哈夫曼编码") : tr("重建哈夫曼编码"), kColorPhase);

    if (info.codes.empty()) {
        log(tr("  （空）"), kColorCode);
    } else {
        std::vector<std::pair<huftre::Byte, std::string>> items(
            info.codes.begin(), info.codes.end());
        std::sort(items.begin(), items.end(),
                  [](const auto &a, const auto &b) { return a.first < b.first; });
        const int n = static_cast<int>(items.size());
        int idx = 0;
        for (const auto &kv : items) {
            const QString hex = QString::number(kv.first, 16).toUpper().rightJustified(2, '0');
            log(tr("  Char 0x%1  ->  %2")
                    .arg(hex, QString::fromStdString(kv.second)), kColorCode);
            ++idx;
            m_progressBar->setValue(60 + idx * 40 / n);
            QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
            QThread::msleep(8);
        }
    }

    m_progressBar->setValue(100);
}

bool MainWindow::runOperation(bool compressMode)
{
    const QString inPath = m_inputEdit->text().trimmed();
    if (inPath.isEmpty()) {
        QMessageBox::warning(this, tr("缺少输入文件"), tr("请先选择输入文件。"));
        return false;
    }
    if (!QFileInfo::exists(inPath)) {
        QMessageBox::warning(this, tr("文件不存在"),
                             tr("输入文件不存在：\n%1").arg(inPath));
        return false;
    }

    QString outPath = m_outputEdit->text().trimmed();
    if (outPath.isEmpty()) {
        if (compressMode) {
            outPath = inPath + ".huf";
        } else if (inPath.endsWith(".huf", Qt::CaseInsensitive)) {
            outPath = inPath.left(inPath.size() - 4);
        } else {
            outPath = inPath + ".out";
        }
        m_outputEdit->setText(outPath);
    }
    if (QFileInfo(outPath).absoluteFilePath() == QFileInfo(inPath).absoluteFilePath()) {
        QMessageBox::warning(this, tr("路径冲突"), tr("输入与输出路径不能相同。"));
        return false;
    }

    const QString opName = compressMode ? tr("压缩") : tr("解压");

    // 重置进度
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(0);

    QApplication::setOverrideCursor(Qt::WaitCursor);
    m_compressButton->setEnabled(false);
    m_decompressButton->setEnabled(false);

    log(tr("▶ 开始%1：%2").arg(opName, inPath), kColorAccent);

    // 阶段动画（压缩 / 解压使用不同的步骤名）
    const QStringList phases = compressMode
            ? QStringList{ tr("读取源文件"), tr("统计字节频率"),
                           tr("构建哈夫曼树"), tr("生成编码表"), tr("写入压缩文件") }
            : QStringList{ tr("读取压缩文件"), tr("校验文件头"), tr("解析频率表"),
                           tr("重建哈夫曼树"), tr("还原字节流"), tr("写入解压文件") };

    const int phaseCount = phases.size();
    for (int i = 0; i < phaseCount; ++i) {
        animatePhase(phases.at(i), kColorPhase);
        m_progressBar->setValue((i + 1) * 30 / phaseCount);
    }

    // 真正的核心计算（同步、瞬间完成）
    QElapsedTimer timer;
    timer.start();
    std::string err;
    lmz::HuffmanInfo info;
    const std::filesystem::path inFs(inPath.toStdWString());
    const std::filesystem::path outFs(outPath.toStdWString());
    const bool ok = compressMode
            ? lmz::compressFile(inFs, outFs, &err, &info)
            : lmz::decompressFile(inFs, outFs, &err, &info);
    const qint64 ms = timer.elapsed();

    if (!ok) {
        const QString reason = err.empty()
                ? tr("未知错误")
                : QString::fromUtf8(err.c_str());
        log(tr("✘ %1失败：%2").arg(opName, reason), kColorErr);
        m_progressBar->setValue(0);
        QApplication::restoreOverrideCursor();
        m_compressButton->setEnabled(true);
        m_decompressButton->setEnabled(true);
        statusBar()->showMessage(tr("%1失败").arg(opName));
        QMessageBox::critical(this, tr("%1失败").arg(opName), reason);
        return false;
    }

    // 用真实数据刷出频率表和编码表
    showHuffmanInfo(info, compressMode);

    const QFileInfo inInfo(inPath);
    const QFileInfo outInfo(outPath);
    log(tr("✔ %1完成：%2 → %3").arg(opName, inPath, outPath), kColorOk);
    log(tr("  原始大小：%1 字节").arg(inInfo.size()), kColorInfo);
    log(tr("  输出大小：%1 字节").arg(outInfo.size()), kColorInfo);
    log(tr("  耗时：%1 毫秒").arg(ms), kColorInfo);
    if (compressMode && inInfo.size() > 0) {
        const double ratio = 100.0 * outInfo.size() / inInfo.size();
        log(tr("  压缩率：%1%").arg(ratio, 0, 'f', 2), kColorInfo);
    }

    m_progressBar->setValue(100);
    QApplication::restoreOverrideCursor();
    m_compressButton->setEnabled(true);
    m_decompressButton->setEnabled(true);
    statusBar()->showMessage(tr("%1完成，耗时 %2 毫秒").arg(opName).arg(ms));
    return true;
}
