#ifndef STEPS_WIDGET_H
#define STEPS_WIDGET_H

#include "../core/TraverseTypes.h"
#include <QScrollArea>
#include <QTextBrowser>
#include <QWidget>

namespace traverse {

class StepsWidget : public QWidget {
    Q_OBJECT
public:
    explicit StepsWidget(QWidget* parent = nullptr);

    void setResult(const TraverseResult& result);
    int scrollPosition() const;
    void setScrollPosition(int pos);

private:
    QTextBrowser* m_browser = nullptr;
};

} // namespace traverse

#endif // STEPS_WIDGET_H
