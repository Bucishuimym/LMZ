#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>

class QLineEdit;
class QProgressBar;
class QPushButton;
class QTextEdit;

namespace lmz {
struct HuffmanInfo;
}

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

private slots:
    void chooseInput();
    void chooseOutput();
    void runCompress();
    void runDecompress();

private:
    void log(const QString &msg, const QString &color = QString());
    void logHtml(const QString &html);
    void animatePhase(const QString &base, const QString &color);
    void showHuffmanInfo(const lmz::HuffmanInfo &info, bool compressMode);
    bool runOperation(bool compressMode);

    QLineEdit *m_inputEdit;
    QLineEdit *m_outputEdit;
    QTextEdit *m_logEdit;
    QProgressBar *m_progressBar;
    QPushButton *m_compressButton;
    QPushButton *m_decompressButton;
};

#endif // MAINWINDOW_H
