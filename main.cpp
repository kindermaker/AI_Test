#include <QApplication>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QMainWindow>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QWidget>
#include <algorithm>

class CropPreview final : public QWidget {
public:
    explicit CropPreview(QWidget *parent = nullptr) : QWidget(parent) {
        setMinimumSize(400, 300);
        setMouseTracking(true);
        setStyleSheet("background:#24272b; border:1px solid #3d4249; border-radius:8px;");
    }

    void setImage(const QImage &image) {
        image_ = image;
        const int maxSide = std::min(image_.width(), image_.height());
        side_ = std::min(side_, maxSide);
        selection_ = QRect((image_.width()-side_)/2, (image_.height()-side_)/2, side_, side_);
        update();
    }
    void setSide(int side) {
        if (image_.isNull()) { side_ = side; return; }
        side_ = std::clamp(side, 1, std::min(image_.width(), image_.height()));
        selection_.setSize(QSize(side_, side_));
        clampSelection();
        update();
    }
    int side() const { return side_; }
    QImage croppedImage() const { return image_.isNull() || selection_.isEmpty() ? QImage() : image_.copy(selection_); }
    std::function<void(int)> onSideChanged;

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.fillRect(rect(), QColor(36,39,43));
        if (image_.isNull()) {
            painter.setPen(QColor(199,203,209));
            painter.drawText(rect(), Qt::AlignCenter, "选择图片后，拖动鼠标定位正方形裁剪区域");
            return;
        }
        const QSize fitted = image_.size().scaled(size()-QSize(24,24), Qt::KeepAspectRatio);
        imageRect_ = QRect((width()-fitted.width())/2, (height()-fitted.height())/2, fitted.width(), fitted.height());
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(imageRect_, image_);
        const QRect selectionOnScreen = sourceToScreen(selection_);
        QPainterPath outside;
        outside.addRect(imageRect_);
        QPainterPath inside;
        inside.addRect(selectionOnScreen);
        painter.fillPath(outside.subtracted(inside), QColor(0,0,0,115));
        painter.setPen(QPen(QColor(50,170,255), 2));
        painter.drawRect(selectionOnScreen);
        painter.setPen(QColor(255,255,255));
        painter.drawText(selectionOnScreen.adjusted(7,5,-6,-5), Qt::AlignLeft|Qt::AlignTop,
                         QString("%1 × %1 px").arg(side_));
    }
    void mousePressEvent(QMouseEvent *event) override {
        if (image_.isNull() || event->button()!=Qt::LeftButton || !imageRect_.contains(event->pos())) return;
        dragging_ = true;
        moveSelectionTo(event->pos());
    }
    void mouseMoveEvent(QMouseEvent *event) override {
        if (dragging_) moveSelectionTo(event->pos());
    }
    void mouseReleaseEvent(QMouseEvent *event) override {
        if (event->button()==Qt::LeftButton) { dragging_=false; moveSelectionTo(event->pos()); }
    }
    void resizeEvent(QResizeEvent *event) override { QWidget::resizeEvent(event); update(); }

private:
    QRect sourceToScreen(const QRect &source) const {
        if (image_.isNull() || imageRect_.isEmpty()) return {};
        const double sx=double(imageRect_.width())/image_.width();
        const double sy=double(imageRect_.height())/image_.height();
        return QRect(imageRect_.left()+qRound(source.left()*sx), imageRect_.top()+qRound(source.top()*sy),
                     qRound(source.width()*sx), qRound(source.height()*sy));
    }
    QPoint screenToSource(const QPoint &point) const {
        const double sx=double(image_.width())/imageRect_.width();
        const double sy=double(image_.height())/imageRect_.height();
        return QPoint(qRound((point.x()-imageRect_.left())*sx), qRound((point.y()-imageRect_.top())*sy));
    }
    void moveSelectionTo(const QPoint &point) {
        QPoint source=screenToSource(point);
        selection_.moveTopLeft(QPoint(source.x()-side_/2, source.y()-side_/2));
        clampSelection();
        update();
    }
    void clampSelection() {
        if (image_.isNull()) return;
        selection_.moveLeft(std::clamp(selection_.left(), 0, std::max(0,image_.width()-side_)));
        selection_.moveTop(std::clamp(selection_.top(), 0, std::max(0,image_.height()-side_)));
        selection_.setSize(QSize(side_,side_));
    }
    QImage image_;
    QRect imageRect_;
    QRect selection_;
    int side_=256;
    bool dragging_=false;
};

class ImgCutWindow final : public QMainWindow {
public:
    ImgCutWindow() {
        setWindowTitle("ImgCutTool - 图片裁剪工具");
        resize(760,560); setMinimumSize(620,460);
        auto *central=new QWidget(this); auto *layout=new QVBoxLayout(central);
        layout->setContentsMargins(24,20,24,20); layout->setSpacing(14);
        auto *title=new QLabel("图片裁剪工具",central); QFont font=title->font(); font.setPointSize(18); font.setBold(true); title->setFont(font); layout->addWidget(title);
        auto *controls=new QHBoxLayout;
        chooseButton_=new QPushButton("选择图片…",central); chooseButton_->setMinimumHeight(36); controls->addWidget(chooseButton_);
        pathLabel_=new QLabel("尚未选择图片",central); pathLabel_->setStyleSheet("color:#777;"); controls->addWidget(pathLabel_,1);
        controls->addWidget(new QLabel("正方形边长",central));
        sizeInput_=new QSpinBox(central); sizeInput_->setRange(1,100000); sizeInput_->setValue(256); sizeInput_->setSuffix(" px"); sizeInput_->setFixedWidth(120); controls->addWidget(sizeInput_);
        layout->addLayout(controls);
        preview_=new CropPreview(central); layout->addWidget(preview_,1);
        auto *bottom=new QHBoxLayout;
        infoLabel_=new QLabel("支持 PNG、JPG、BMP、GIF、TIFF。拖动图片移动裁剪框。",central); infoLabel_->setStyleSheet("color:#777;"); bottom->addWidget(infoLabel_,1);
        cropButton_=new QPushButton("裁剪并保存…",central); cropButton_->setMinimumSize(140,38); cropButton_->setEnabled(false); bottom->addWidget(cropButton_);
        layout->addLayout(bottom); setCentralWidget(central);
        connect(chooseButton_,&QPushButton::clicked,this,[this]{chooseImage();});
        connect(cropButton_,&QPushButton::clicked,this,[this]{cropAndSave();});
        connect(sizeInput_,QOverload<int>::of(&QSpinBox::valueChanged),this,[this](int value){preview_->setSide(value);updateInfo();});
        preview_->onSideChanged=[this](int value){if(sizeInput_->value()!=value)sizeInput_->setValue(value);};
    }
private:
    void chooseImage() {
        const QString path=QFileDialog::getOpenFileName(this,"选择图片",{},"图片文件 (*.png *.jpg *.jpeg *.bmp *.gif *.tif *.tiff)");
        if(path.isEmpty())return;
        QImage loaded(path);
        if(loaded.isNull()){QMessageBox::warning(this,"打开失败","无法读取这张图片。");return;}
        sourceImage_=loaded; sourcePath_=path;
        pathLabel_->setText(QFileInfo(path).fileName()); pathLabel_->setToolTip(path);
        sizeInput_->setMaximum(std::min(loaded.width(),loaded.height()));
        preview_->setImage(loaded); preview_->setSide(sizeInput_->value()); cropButton_->setEnabled(true); updateInfo();
    }
    void updateInfo() {
        if(sourceImage_.isNull())return;
        infoLabel_->setText(QString("原图 %1 × %2 px  ·  裁剪 %3 × %3 px  ·  拖动图片定位选区")
                            .arg(sourceImage_.width()).arg(sourceImage_.height()).arg(preview_->side()));
    }
    void cropAndSave() {
        const QImage result=preview_->croppedImage();
        if(result.isNull()){QMessageBox::information(this,"尚未选择图片","请先选择一张图片。");return;}
        const QString suggested=QFileInfo(sourcePath_).path()+"/"+QFileInfo(sourcePath_).completeBaseName()+"_"+
            QString::number(result.width())+"x"+QString::number(result.height())+".png";
        const QString path=QFileDialog::getSaveFileName(this,"保存裁剪图片",suggested,"PNG 图片 (*.png);;JPEG 图片 (*.jpg *.jpeg);;BMP 图片 (*.bmp)");
        if(path.isEmpty())return;
        if(!result.save(path)){QMessageBox::warning(this,"保存失败","无法保存图片，请检查文件路径。");return;}
        QMessageBox::information(this,"裁剪完成",QString("已保存 %1 × %2 像素图片：\n%3").arg(result.width()).arg(result.height()).arg(path));
    }
    QPushButton *chooseButton_=nullptr,*cropButton_=nullptr;
    QLabel *pathLabel_=nullptr,*infoLabel_=nullptr;
    QSpinBox *sizeInput_=nullptr;
    CropPreview *preview_=nullptr;
    QImage sourceImage_;
    QString sourcePath_;
};

int main(int argc,char *argv[]){QApplication app(argc,argv);ImgCutWindow window;window.show();return app.exec();}

