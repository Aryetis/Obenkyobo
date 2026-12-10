#include "Src/Pages/NoteDisplayPage.h"
#include "Src/GetMy.h"
#include "Src/Widgets/FileEntryWidget.h"
#include "Src/mainwindow.h"
#include "Src/GetMy.h"
#include "Src/Tools.h"
#include "Src/Pages/FntSettingsPage.h"
#include "Src/Pages/AppSettingsPage.h"
#include "Src/Pages/VocabularyDisplayPage.h"
#include <QScrollBar>
#include <ui_NoteDisplayPage.h>

NoteDisplayPage::NoteDisplayPage(QWidget *parent) :
    QWidget(parent), ui(new Ui::NoteDisplayPage), curFileInfo()
{
    ui->setupUi(this);

    ui->TextBrowser->setTextInteractionFlags( Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
    ui->TextBrowser->setOpenLinks(false);
    ui->TextBrowser->setOpenExternalLinks(false);

    GetMy::Instance().SetNoteDisplayPageInst(this);
}

NoteDisplayPage::~NoteDisplayPage()
{
    delete ui;
}

bool NoteDisplayPage::eventFilter(QObject *obj, QEvent *event)
{
    if ( obj == ui->NoteDisplayScrollArea->verticalScrollBar()
        && (event->type() == QEvent::Type::Show ||
            event->type() == QEvent::Type::Hide))
    {
        GetMy::Instance().MainWindowInst().AggressiveClearScreen();
        ui->NoteDisplayScrollArea->verticalScrollBar()->setFocus();
    }

    return false;
}

void NoteDisplayPage::ApplyStyleSheet()
{
    // Does not work on markdown file... keep it for .txt files
    ui->TextBrowser->setFontPointSize(GetMy::Instance().FntSettingsPageInst().GetNotesSize());

    // stylesheet (+ font scaling for markdown)
    QColor baseBackgroundColor = QApplication::palette().window().color();
    // Adding margin for stuff like ordered list that can get printed out of screen otherwise
    ui->TextBrowser->document()->setDocumentMargin((GetMy::Instance().Descriptor().height/100.0f)*1.5f);
    QString textAreaStylesheet = QString("background-color:rgb(%1,%2,%3); font-size: %4pt;").arg(
        QString::number(baseBackgroundColor.red()),
        QString::number(baseBackgroundColor.green()),
        QString::number(baseBackgroundColor.blue()),
        QString::number(GetMy::Instance().FntSettingsPageInst().GetNotesSize()));
    ui->TextBrowser->setStyleSheet(textAreaStylesheet);
}

void NoteDisplayPage::Populate(NoteFileEntryWidget const* nfew)
{
    ApplyStyleSheet();

    // Refresh on scrollbar actions thingy
    ui->NoteDisplayScrollArea->verticalScrollBar()->installEventFilter(this);

    if (!nfew->FileInfo().isFile())
    {
        std::cerr << "NoteDisplayPage::Populate with invalid file" << std::endl;
        return;
    }
    else
    {
        if (nfew->FileInfo().suffix() == "md")
        {
            ui->TextBrowser->document()->clear();
            ui->TextBrowser->setMarkdown(GetFileInString(nfew->FileInfo(), true));
        }
        else if (nfew->FileInfo().suffix() == "txt")
        {
            // clear() needed otherwise the whole text is displayed as a hyperlink when coming from a .md link because ...
            ui->TextBrowser->document()->clear();
            ui->TextBrowser->setPlainText(GetFileInString(nfew->FileInfo()));
        }
        else
        {
            std::cerr << "NoteDisplayPage::Populate with invalid extension" << std::endl;
            return;
        }
    }

    // keep a copy of QFileInfo, used to get current path for local links in text
    curFileInfo = nfew->FileInfo();
}

QString NoteDisplayPage::GetFileInString(QFileInfo const& fileInfo, bool applyColorTags /*= false*/) const
{
    QFile file(fileInfo.absoluteFilePath());
    if (!file.open(QFile::ReadOnly | QFile::Text))
    {
        std::cerr << "ERROR : Could not open file properly" << std::endl;
        return "ERROR : Could not open file properly";
    }
    else
    {
        QTextStream fs(&file);
        QString content {fs.readAll()};

        if (content.trimmed() == "")
        {
            return "FILE IS EMPTY :(";
        }
        else if(applyColorTags)
        {
            //************** ADDITIONAL COLOR MARKDOWN SHORTCUT ***************
            // transform this : <red> BLAH </red>||</>
            // into this : <font color="red"> BLAH </font>
            // Also support multi lines and nested ones
            // captured colors match with SVG Color names spec
            // https://www.w3.org/TR/SVG11/types.html#ColorKeywords
            // LIMITATION 1 : Everything in between <color> tags must be cleansed from \n \r
            //                otherwise it can mess up the margin-left propery and even change display order /
            //                push it further down the document... Thanks qt
            //                Or.... we can manually introduce <font color="red" at the start of every new line
            //                included in between tags... Let's try that...
            // LIMITATION 2 : If you take the following text :
            //                    <red>
            //                    line 1
            //                    </>
            //                It will introcuce an empty <font color='red'></font>, creating a space before "line 1"
            //                => let's prevent the insertion of empty <font></font> insertion
            //                   (only) when detecting an "open sequence"/<color>. Keep in mind that chaining two+ real empty lines,
            //                   is markdown new paragraph syntax.
            // BONUS : "Yes but what about old mac return characters line break ? shouldn't you use "(\r\n|\r|\n) ?"
            //         Can't test, don't care... Get some computer from this century.
            //*****************************************************************
            static const QRegularExpression colorSyntaxRegex {"(?:<([/a-zA-Z]*)>)(\r?\n)?|(\r?\n)"}; // reminder, (?:azeaze) non capturing group
            QRegularExpressionMatchIterator regexMatchIterator {colorSyntaxRegex.globalMatch(content)};
            int offset=0; // difference builds up as we replace text
            QQueue<QString> colorStack;
            QVector<int> malformedColorSqcPos;
            while(regexMatchIterator.hasNext())
            {
                QRegularExpressionMatch match = regexMatchIterator.next();
                QString replaceBy{""};
                /******** opening color sequence ********/
                if(QColor::colorNames().contains(match.captured(1)))
                {
                    colorStack.enqueue(match.captured(1));
                    if (QChar nextChar = content.at(match.capturedEnd()+offset); nextChar == '\n' || nextChar == '\r')
                    {
                        content = content.remove(match.capturedStart()+offset, match.capturedLength());
                        offset -= match.captured().length();
                    }
                    else
                        replaceBy = "<font color='"+match.captured(1)+"'>";
                }
                /******** closing color sequence (handle both </> and </red> but not </span>) ********/
                else if (QString colorMatched{match.captured(1).mid(1, match.captured(1).length()-1)}; match.captured(1) == "/"
                    || ( match.captured(1).length() > 1 && match.captured(1).at(0) == '/' && QColor::colorNames().contains(colorMatched)))
                {
                    if (colorStack.empty())
                    {
                        std::cerr << "ERROR : <color> markdown shortcut malformed, ends at " << match.capturedStart()+offset << std::endl;
                        if (malformedColorSqcPos.length() < 10) // let's not risk "infinite" logs
                            malformedColorSqcPos.push_back(match.capturedStart()); // non offseted position, as it's for user log.
                    }
                    else
                        colorStack.dequeue();

                    // Don't eat the line return (if there is any) => add it back
                    replaceBy = "</font>"+match.captured(2);
                }
                /******** Repeating <font> tag for each new line ********/
                else if(!colorStack.empty() && !match.captured(3).isEmpty())
                    replaceBy = "</font>\n<font color='"+colorStack.head()+"'>";

                /******** Let's actually replace things now ********/
                if (replaceBy != "")
                {
                    // Can't use QString::replace(int i, int n, QString), cause it can go out of expected range and overwrite stuff
                    content = content.remove(match.capturedStart()+offset,match.capturedLength());
                    content = content.insert(match.capturedStart()+offset, replaceBy);
                    offset += replaceBy.length()-match.captured().length();
                }
            }

            if (!malformedColorSqcPos.empty())
            {
                QString errorMsg {[&]()
                {
                    QString ret {fileInfo.fileName()+" is malformed. Check the <color> tags at character position(s); "};
                    for(int i:malformedColorSqcPos)
                        ret += QString::number(i)+", ";
                    ret = ret.left(ret.length()-2)+".";
                    return ret;
                }()};
                GetMy::Instance().ToolsInst().DisplayPopup(errorMsg);
            }
        }

        // std::cout << content.toStdString() << std::endl;
        return content;
    }
}

void NoteDisplayPage::on_TextBrowser_anchorClicked(const QUrl &arg1)
{
    // QUrl::fromPercentEncoding otherwise ${NotesHome} is interpreted as %7BNotesHome%7D
    QString link = QUrl::fromPercentEncoding(arg1.toString().toUtf8());
    if (link.isEmpty())
    {
        GetMy::Instance().ToolsInst().DisplayPopup("Empty link");
        return;
    }

    // Local shortcut
    if (link.startsWith("./"))
        link.replace(0, 2, curFileInfo.absolutePath()+'/');
    else
    {
        // Replace ${NotesHome}, ${NH}, ${VocabHome} or ${VH}
        static const QRegularExpression regex(R"(\$\{(NotesHome|NH|VocabHome|VH)\})");
        QRegularExpressionMatch m = regex.match(link);

        if (m.hasMatch())
        {
            QString token = m.captured(1);
            QString const replacement = [&token]()
            {
                if (token == "NotesHome" || token == "NH")
                    return GetMy::Instance().AppSettingsPageInst().GetNoteExplorerHomePath();
                else
                    return GetMy::Instance().AppSettingsPageInst().GetVocabExplorerHomePath();
            }();
            link.replace(m.capturedStart(), m.capturedLength(), replacement);
        }
    }

    // Sanity Checks and refresh
    QFileInfo fileInfo {link};
    if (fileInfo.isFile() )
    {
        if (fileInfo.suffix().compare("txt", Qt::CaseInsensitive) == 0 || fileInfo.suffix().compare("md", Qt::CaseInsensitive) == 0)
        {
            NoteFileEntryWidget nfew {fileInfo, this};
            Populate(&nfew);
        }
        else if (fileInfo.suffix().compare("oben", Qt::CaseInsensitive) == 0)
        {
            VocabFileEntryWidget vfew{fileInfo};
            GetMy::Instance().VocabularyDisplayPageInst().InitializeGrid(&vfew);
            GetMy::Instance().MainWindowInst().SwitchStackedWidgetIndex(8);
        }
    }
    else
        GetMy::Instance().ToolsInst().DisplayPopup("Incorrect link to "+link);
}

