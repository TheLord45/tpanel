/*
 * Copyright (C) 2020 to 2026 by Andreas Theofilu <andreas@theosys.at>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software Foundation,
 * Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301  USA
 */

#include <exception>
#include <fstream>
#ifdef __MACH__
#include <json/json.h>
#else
#include <jsoncpp/json/json.h>
#endif
#include <unistd.h>

#include <core/SkFont.h>
#include <core/SkFontMetrics.h>
#include <core/SkTextBlob.h>

#include "tresources.h"
#include "texpat++.h"
#include "tpagemanager.h"
#include "tsubpage.h"
#include "tdrawimage.h"
#include "ttpinit.h"
#include "tconfig.h"
#include "ttpinit.h"
#include "terror.h"
#if TESTMODE == 1
#include "testmode.h"
#endif

#if __cplusplus < 201402L
#   error "This module requires at least C++14 standard!"
#else
#   if __cplusplus < 201703L
#       include <experimental/filesystem>
namespace fs = std::experimental::filesystem;
#       warning "Support for C++14 and experimental filesystem will be removed in a future version!"
#   else
#       include <filesystem>
#       ifdef __ANDROID__
namespace fs = std::__fs::filesystem;
#       else
namespace fs = std::filesystem;
#       endif
#   endif
#endif

using std::string;
using std::vector;
using std::ifstream;
using namespace Button;
using namespace Expat;

extern TPageManager *gPageManager;

TSubPage::TSubPage(const string& name)
    : mFile(name)
{
    DECL_TRACER("TSubPage::TSubPage(const string& path)");
    TError::clear();

    string projectPath = TConfig::getProjectPath();

    if (!fs::exists(projectPath + "/prj.xma") && !fs::exists(projectPath + "/prj_.json"))
    {
        MSG_ERROR("No project configuration found at path " << projectPath << "!");
        return;
    }

    string path = makeFileName(projectPath, name);

    if (isValidFile())
        mFName = getFileName();
    else
    {
        MSG_ERROR("Either the path \"" << projectPath << "\" or the file name \"" << name << "\" is invalid!");
        TError::SetError();
        return;
    }

    if (gPageManager)
    {
        if (!_displayButton)
            _displayButton = gPageManager->getCallbackDB();

        if (!_setBackground)
            _setBackground = gPageManager->getCallbackBG();

        if (!_playVideo)
            _playVideo = gPageManager->getCallbackPV();

        if (!_callDropSubPage)
            _callDropSubPage = gPageManager->getCallDropSubPage();
    }

    if (TTPInit::isTsf())
        initTsf();
    else
        initialize();
}

TSubPage::~TSubPage()
{
    DECL_TRACER("TSubPage::~TSubPage()");

    if (mSubpage.name.empty())
    {
        MSG_WARNING("Invalid page found!");
        return;
    }

    MSG_DEBUG("Destroing subpage " << mSubpage.pageID << ": " << mSubpage.name);

    BUTTONS_T *b = TPageInterface::getButtons();
    BUTTONS_T *next = nullptr;

    while (b)
    {
        next = b->next;

        if (b->button)
        {
            // If this is a system button, we must remove it first from the list
            dropButton(b->button);
            delete b->button;
        }

        delete b;
        b = next;
    }

    setButtons(nullptr);
}

void TSubPage::initialize()
{
    DECL_TRACER("TSubPage::initialize()");

    if (mFName.empty())
        return;

    TError::clear();
    TExpat xml(mFName);

    if (!TTPInit::isG5())
        xml.setEncoding(ENC_CP1250);

    if (!xml.parse())
        return;

    int depth = 0;
    size_t index = 0;
    size_t oldIndex = 0;
    string ename, content;
    vector<ATTRIBUTE_t> attrs;

    if ((index = xml.getElementIndex("page", &depth)) == TExpat::npos)
    {
        MSG_ERROR("Element \"page\" with attribute \"type\" was not found! Invalid XML file!");
        TError::SetError();
        return;
    }

    attrs = xml.getAttributes();
    string stype = xml.getAttribute("type", attrs);

    if (stype.compare("subpage") != 0)
    {
        MSG_ERROR("The type " << stype << " is invalid for a subpage!");
        TError::SetError();
        return;
    }

    mSubpage.popupType = xml.getAttribute("popupType", attrs);  // popup or subpage
    int bmIndex = 0;

    while ((index = xml.getNextElementFromIndex(index, &ename, &content, &attrs)) != TExpat::npos)
    {
        MSG_DEBUG("Processing element: " << ename);

        if (ename.compare("pageID") == 0)
            mSubpage.pageID = xml.convertElementToInt(content);
        else if (ename.compare("name") == 0)
            mSubpage.name = content;
        else if (ename.compare("left") == 0)
        {
            mSubpage.left = xml.convertElementToInt(content);
            mSubpage.leftOrig = mSubpage.left;
        }
        else if (ename.compare("top") == 0)
        {
            mSubpage.top = xml.convertElementToInt(content);
            mSubpage.topOrig = mSubpage.top;
        }
        else if (ename.compare("width") == 0)
        {
            mSubpage.width = xml.convertElementToInt(content);
            mSubpage.widthOrig = mSubpage.width;
        }
        else if (ename.compare("height") == 0)
        {
            mSubpage.height = xml.convertElementToInt(content);
            mSubpage.heightOrig = mSubpage.height;
        }
        else if (ename.compare("showLocX") == 0)
            mSubpage.showLockX = xml.convertElementToInt(content);
        else if (ename.compare("collapseDirection") == 0)
            mSubpage.collapseDirection = static_cast<COLDIR_t>(xml.convertElementToInt(content));
        else if (ename.compare("collapseOffset") == 0)
        {
            mSubpage.collapseOffset = xml.convertElementToInt(content);

            if (mSubpage.collapseOffset > 0)
                mSubpage.collapsible = true;
        }
        else if (ename.compare("group") == 0)
            mSubpage.group = content;
        else if (ename.compare("modal") == 0)
            mSubpage.modal = xml.convertElementToInt(content);
        else if (ename.compare("showEffect") == 0)
            mSubpage.showEffect = static_cast<SHOWEFFECT>(xml.convertElementToInt(content));
        else if (ename.compare("showTime") == 0)
            mSubpage.showTime = xml.convertElementToInt(content);
        else if (ename.compare("hideTime") == 0)
            mSubpage.hideTime = xml.convertElementToInt(content);
        else if (ename.compare("hideEffect") == 0)
            mSubpage.hideEffect = static_cast<SHOWEFFECT>(xml.convertElementToInt(content));
        else if (ename.compare("timeout") == 0)
            mSubpage.timeout = xml.convertElementToInt(content);
        else if (ename.compare("resetPos") == 0)
            mSubpage.resetPos = xml.convertElementToInt(content);
        else if (ename.compare("button") == 0)      // Read a button
        {
            try
            {
                TError::clear();
                TButton *button = new TButton();
                TPageInterface::registerListCallback<TSubPage>(button, this);
                button->setPalette(mPalette);
                button->setFonts(getFonts());
                index = button->initialize(&xml, index);
                button->setParentSize(mSubpage.width, mSubpage.height);
                button->registerCallback(_displayButton);
                button->regCallPlayVideo(_playVideo);

                if (TError::isError())
                {
                    PRINT_LAST_ERROR();
                    MSG_ERROR("Dropping button because of previous errors!");
                    delete button;
                    return;
                }

                button->setHandle(((mSubpage.pageID << 16) & 0xffff0000) | button->getButtonIndex());
                button->createButtons();
                addButton(button);
                string sType1 = xml.getElementTypeStr(index);
                string sType2 = xml.getElementTypeStr(index+1);
                MSG_DEBUG("Element type 1: " << sType1);
                MSG_DEBUG("Element type 2: " << sType2);

                if (xml.isElementTypeEnd(index+1))
                    index++;        // Jump over the end tag of the button.
            }
            catch (std::exception& e)
            {
                MSG_ERROR("Memory exception: " << e.what());
                TError::SetError();
                return;
            }
        }
        else if (ename.compare("sr") == 0)
        {
            SR_T sr;
            sr.number = xml.getAttributeInt("number", attrs);
            bmIndex = 0;

            while ((index = xml.getNextElementFromIndex(index, &ename, &content, &attrs)) != TExpat::npos)
            {
                if (ename.compare("bs") == 0)
                    sr.bs = content;
                else if (ename.compare("cb") == 0)
                    sr.cb = content;
                else if (ename.compare("cf") == 0)
                    sr.cf = content;
                else if (ename.compare("ct") == 0)
                    sr.ct = content;
                else if (ename.compare("ec") == 0)
                    sr.ec = content;
                else if (ename.compare("bm") == 0)
                    sr.bm = content;
                else if (ename.compare("mi") == 0)
                    sr.mi = content;
                else if (ename.compare("ji") == 0)
                    sr.ji = xml.convertElementToInt(content);
                else if (ename.compare("jb") == 0)
                    sr.jb = xml.convertElementToInt(content);
                else if (ename.compare("fi") == 0)
                    sr.fi = xml.convertElementToInt(content);
                else if (ename.compare("ii") == 0)
                    sr.ii = xml.convertElementToInt(content);
                else if (ename.compare("ix") == 0)
                    sr.ix = xml.convertElementToInt(content);
                else if (ename.compare("iy") == 0)
                    sr.iy = xml.convertElementToInt(content);
                else if (ename.compare("oo") == 0)
                    sr.oo = xml.convertElementToInt(content);
                else if (ename.compare("te") == 0)
                    sr.te = content;
                else if (ename.compare("tx") == 0)
                    sr.tx = xml.convertElementToInt(content);
                else if (ename.compare("ty") == 0)
                    sr.ty = xml.convertElementToInt(content);
                else if (ename.compare("et") == 0)
                    sr.et = xml.convertElementToInt(content);
                else if (ename.compare("ww") == 0)
                    sr.ww = xml.convertElementToInt(content);
                else if (ename.compare("jt") == 0)
                    sr.jt = static_cast<ORIENTATION>(xml.convertElementToInt(content));
                else if (ename.compare("ff") == 0)      // G5 font file name
                    sr.ff = content;
                else if (ename.compare("fs") == 0)      // G5 font size
                    sr.fs = xml.convertElementToInt(content);
                else if (ename.compare("bitmapEntry") == 0)
                {
                    string fname;
                    BITMAPS_t bitmapEntry;
                    MSG_DEBUG("Section: " << ename);

                    while ((index = xml.getNextElementFromIndex(index, &fname, &content, &attrs)) != TExpat::npos)
                    {
                        if (fname.compare("fileName") == 0)
                            sr.bitmaps[bmIndex].fileName = content;
                        else if (fname.compare("justification") == 0)
                            sr.bitmaps[bmIndex].justification = static_cast<ORIENTATION>(xml.convertElementToInt(content));
                        else if (fname.compare("offsetX") == 0)
                            sr.bitmaps[bmIndex].offsetX = xml.convertElementToInt(content);
                        else if (fname.compare("offsetY") == 0)
                            sr.bitmaps[bmIndex].offsetY = xml.convertElementToInt(content);

                        oldIndex = index;
                    }

                    MSG_DEBUG("Found image: " << sr.bitmaps[bmIndex].fileName <<
                              ", justification: " << sr.bitmaps[bmIndex].justification <<
                              ", Offset: " << sr.bitmaps[bmIndex].offsetX <<
                              "x" << sr.bitmaps[bmIndex].offsetY);
                    sr.bitmaps[bmIndex].index = bmIndex + 1;
                    bmIndex++;

                    if (index == TExpat::npos)
                        index = oldIndex + 1;
                }
                else if (ename.compare("gradientColors") == 0)  // G5 gradient colors
                {
                    string fname;
                    MSG_DEBUG("Section: " << ename);

                    while ((index = xml.getNextElementFromIndex(index, &fname, &content, &attrs)) != TExpat::npos)
                    {
                        if (fname.compare("gradientColor") == 0)
                        {
                            sr.gradientColors.push_back(content);
                            MSG_DEBUG("Added gradient color \"" << content << "\"");
                        }

                        oldIndex = index;
                    }

                    if (index == TExpat::npos)
                        index = oldIndex + 1;
                }

                oldIndex = index;
            }

            mSubpage.sr.push_back(sr);
        }
        else if (ename.compare("eventShow") == 0)
        {
            EVENT_t event;
            string fname;

            while ((index = xml.getNextElementFromIndex(index, &fname, &content, &attrs)) != TExpat::npos)
            {
                if (fname.compare("pgFlip") == 0)
                {
                    event.evType = EV_PGFLIP;
                    event.item = xml.getAttributeInt("item", attrs);
                    event.evAction = xml.getAttribute("type", attrs);
                    event.name = content;
                    mSubpage.eventShow.push_back(event);
                }
                else if (fname.compare("launch") == 0)
                {
                    event.evType = EV_LAUNCH;
                    event.item = xml.getAttributeInt("item", attrs);
                    event.ID = xml.getAttributeInt("id", attrs);
                    event.evAction = xml.getAttribute("action", attrs);
                    event.name = content;
                    mSubpage.eventShow.push_back(event);
                }
                else if (fname.compare("command") == 0)
                {
                    event.evType = EV_COMMAND;
                    event.item = xml.getAttributeInt("item", attrs);
                    event.port = xml.getAttributeInt("port", attrs);
                    event.name = content;
                    mSubpage.eventShow.push_back(event);
                }

                oldIndex = index;
            }
        }
        else if (ename.compare("eventHide") == 0)
        {
            EVENT_t event;
            string fname;

            while ((index = xml.getNextElementFromIndex(index, &fname, &content, &attrs)) != TExpat::npos)
            {
                if (fname.compare("pgFlip") == 0)
                {
                    event.evType = EV_PGFLIP;
                    event.item = xml.getAttributeInt("item", attrs);
                    event.evAction = xml.getAttribute("type", attrs);
                    event.name = content;
                    mSubpage.eventHide.push_back(event);
                }
                else if (fname.compare("launch") == 0)
                {
                    event.evType = EV_LAUNCH;
                    event.item = xml.getAttributeInt("item", attrs);
                    event.ID = xml.getAttributeInt("id", attrs);
                    event.evAction = xml.getAttribute("action", attrs);
                    event.name = content;
                    mSubpage.eventHide.push_back(event);
                }
                else if (fname.compare("command") == 0)
                {
                    event.evType = EV_COMMAND;
                    event.item = xml.getAttributeInt("item", attrs);
                    event.port = xml.getAttributeInt("port", attrs);
                    event.name = content;
                    mSubpage.eventHide.push_back(event);
                }

                oldIndex = index;
            }
        }

        if (index == TExpat::npos)
            index = oldIndex + 1;
    }

    setSR(mSubpage.sr);
/*
    if (TStreamError::checkFilter(HLOG_DEBUG))
    {
        MSG_DEBUG("PageID: " << mSubpage.pageID);
        MSG_DEBUG("Name  : " << mSubpage.name);
        MSG_DEBUG("Left  : " << mSubpage.left);
        MSG_DEBUG("Top   : " << mSubpage.top);
        MSG_DEBUG("Width : " << mSubpage.width);
        MSG_DEBUG("Height: " << mSubpage.height);

        vector<SR_T>::iterator iter;
        size_t pos = 1;

        for (iter = mSubpage.sr.begin(); iter != mSubpage.sr.end(); ++iter)
        {
            MSG_DEBUG("   " << pos << ": id: " << iter->number);
            MSG_DEBUG("   " << pos << ": bs: " << iter->bs);
            MSG_DEBUG("   " << pos << ": cb: " << iter->cb);
            MSG_DEBUG("   " << pos << ": cf: " << iter->cf);
            MSG_DEBUG("   " << pos << ": ct: " << iter->ct);
            MSG_DEBUG("   " << pos << ": ec: " << iter->ec);
            MSG_DEBUG("   " << pos << ": bm: " << iter->bm);
            MSG_DEBUG("   " << pos << ": mi: " << iter->mi);
            MSG_DEBUG("   " << pos << ": fi: " << iter->fi);
            pos++;
        }
    }
*/
    // Here the sort function could be called. But it's not necessary because
    // the buttons are stored in ascending Z order. Therefor the following
    // method call is commented out.
    // sortButtons();
}

void TSubPage::initTsf()
{
    DECL_TRACER("TSubPage::initTsf()");

    if (mFName.empty())
        return;

    TError::clear();
    Json::Value root;
    ifstream config_doc(mFName, ifstream::binary);
    config_doc >> root;
    int type = root["type"].asInt();

    if (type != PGT_POPUP && type != PGT_SUBPAGE)
    {
        MSG_ERROR("The type " << type << " is invalid for a popup or a subpage!");
        TError::SetError();
        return;
    }

    if (type == PGT_POPUP)
        mSubpage.popupType = "popup";
    else
        mSubpage.popupType = "subpage";

    mSubpage.pageID = root["pageID"].asInt();
    mSubpage.name = root["name"].asString();
    mSubpage.left = mSubpage.leftOrig = root.get("left", 0).asInt();
    mSubpage.top = mSubpage.topOrig = root.get("top", 0).asInt();
    mSubpage.width = mSubpage.widthOrig = root.get("width", 0).asInt();
    mSubpage.height = mSubpage.heightOrig = root.get("height", 0).asInt();
    mSubpage.showLockX = root.get("showLocX", 0).asInt();
    mSubpage.collapseDirection = static_cast<COLDIR_t>(root.get("collapseDirection", 0).asInt());
    mSubpage.collapseOffset = root.get("collapseOffset", 0).asInt();
    MSG_DEBUG("Page " << mSubpage.pageID << " (" << mSubpage.name << ") is of type " << mSubpage.popupType);

    if (mSubpage.collapseOffset > 0)
        mSubpage.collapsible = true;

    mSubpage.group = root.get("group", "").asString();
    mSubpage.modal = root.get("modal", 0).asInt();
    mSubpage.showEffect = static_cast<SHOWEFFECT>(root.get("showEffect", SE_NONE).asInt());
    mSubpage.showTime = root.get("showTime", 0).asInt();
    mSubpage.hideTime = root.get("hideTime", 0).asInt();
    mSubpage.timeout = root.get("timeout", 0).asInt();
    mSubpage.resetPos = root.get("resetPos", 0).asInt();
    Json::Value objects = root["objects"];

    for (int idx = 0; idx < static_cast<int>(objects.size()); ++idx)
    {
        try
        {
            TError::clear();
            TButton *button = new TButton();
            TPageInterface::registerListCallback<TSubPage>(button, this);
            button->setPalette(mPalette);
            button->setFonts(getFonts());
            button->initTsf(objects[idx]);
            button->setParentSize(mSubpage.width, mSubpage.height);
            button->registerCallback(_displayButton);
            button->regCallPlayVideo(_playVideo);

            if (TError::isError())
            {
                PRINT_LAST_ERROR();
                MSG_ERROR("Dropping button because of previous errors!");
                delete button;
                return;
            }

            button->setHandle(((mSubpage.pageID << 16) & 0xffff0000) | button->getButtonIndex());
            button->createButtons();
            addButton(button);
        }
        catch (std::exception& e)
        {
            MSG_ERROR("Memory exception: " << e.what());
            TError::SetError();
            return;
        }
    }

    Json::Value bsr = root["sr"];
    SR_T sr;
    sr.bs = bsr.get("bs", "").asString();
    sr.cb = TPalette::qcolorToCol(bsr.get("cb", "").asString());
    sr.cf = TPalette::qcolorToCol(bsr.get("cf", "").asString());
    sr.ct = TPalette::qcolorToCol(bsr.get("ct", "").asString());
    sr.ec = TPalette::qcolorToCol(bsr.get("ec", "").asString());
    sr.bm = bsr.get("bm", "").asString();
    sr.mi = bsr.get("mi", "").asString();
    sr.ji = bsr.get("ji", ORI_CENTER_MIDDLE).asInt();
    sr.jb = bsr.get("jb", ORI_CENTER_MIDDLE).asInt();
    sr.fi = bsr.get("fi", 0).asInt();
    sr.ii = bsr.get("ii", 0).asInt();
    sr.ix = bsr.get("ix", 0).asInt();
    sr.iy = bsr.get("iy", 0).asInt();
    sr.oo = bsr.get("oo", -1).asInt();
    sr.te = bsr.get("te", "").asString();
    sr.tx = bsr.get("tx", 0).asInt();
    sr.ty = bsr.get("ty", 0).asInt();
    sr.et = bsr.get("et", 0).asInt();
    sr.ww = bsr.get("ww", 0).asInt();
    sr.jt = static_cast<ORIENTATION>(bsr.get("jt", ORI_CENTER_MIDDLE).asInt());

    if (gPageManager && gPageManager->getFonts())
        sr.ff = gPageManager->getFonts()->getFileName(bsr.get("ff", "").asString());
    else
        sr.ff = bsr.get("ff", "").asString();

    sr.fs = bsr.get("fs", 10).asInt();
    Json::Value bitmaps = bsr["bitmapEntry"];

    for (int idx = 0; idx < static_cast<int>(bitmaps.size()); ++idx)
    {
        sr.bitmaps[idx].fileName = bitmaps[idx].get("fileName", "").asString();
        sr.bitmaps[idx].justification = static_cast<ORIENTATION>(bitmaps[idx].get("justification", ORI_CENTER_MIDDLE).asInt());
        sr.bitmaps[idx].offsetX = bitmaps[idx].get("offsetX", 0).asInt();
        sr.bitmaps[idx].offsetY = bitmaps[idx].get("offsetY", 0).asInt();
        sr.bitmaps[idx].dynamic = bitmaps[idx].get("dynamic", false).asBool();
        sr.bitmaps[idx].index = bitmaps[idx].get("index", 0).asInt();
    }

    Json::Value gc = bsr["gradientColors"];

    for (int idx = 0; idx < static_cast<int>(gc.size()); ++idx)
        sr.gradientColors.push_back(TPalette::qcolorToCol(gc[idx].asString()));

    mSubpage.sr.push_back(sr);
    const vector<string> sev = { "eventShow", "eventHide" };
    vector<string>::const_iterator iter;

    for (iter = sev.cbegin(); iter != sev.cend(); ++iter)
    {
        Json::Value ev = bsr[iter->c_str()];

        for (int idx = 0; idx < static_cast<int>(ev.size()); ++idx)
        {
            EVENT_t event;
            event.evType = static_cast<EVENT_TYPE_t>(ev[idx].get("evType", 0).asInt());
            event.item = ev[idx].get("item", 0).asInt();
            event.ID = ev[idx].get("id", 0).asInt();
            event.evAction = ev[idx].get("evAction", "").asString();
            event.name = ev[idx].get("name", "").asString();
            event.port = ev[idx].get("port", 0).asInt();

            if (iter->compare("eventShow") == 0)
                mSubpage.eventShow.push_back(event);
            else if (iter->compare("eventHide") == 0)
                mSubpage.eventHide.push_back(event);
        }
    }
}

bool TSubPage::createPage(bool force)
{
    DECL_TRACER("TSubPage::createPage(bool force)");

    SkBitmap target;

    if (mPageBackground.empty() || force)
    {
        bool noSr = mSubpage.sr.empty();
        bool isImage = false;
        MSG_DEBUG("Processing subpage " << mSubpage.pageID << ": " << mSubpage.name);

        if (!mPageBackground.empty())
            mPageBackground.reset();

        if (!allocPixels(mSubpage.width, mSubpage.height, &target))
        {
#if TESTMODE == 1
            setScreenDone();
#endif
            return false;
        }

        if (mSubpage.resetPos != 0)
        {
            mSubpage.left = mSubpage.leftOrig;
            mSubpage.top = mSubpage.topOrig;
            mSubpage.width = mSubpage.widthOrig;
            mSubpage.height = mSubpage.heightOrig;
        }

        if (!noSr)
        {
            target.eraseColor(TColor::getSkiaColor(mSubpage.sr[0].cf));
            // Beside the solid background color, we may have a gradient color. If one
            // is defined, we draw it here.
            drawGradients(&target, mSubpage.sr[0], mSubpage.width, mSubpage.height);
        }
        else
        {
            target.eraseColor(SK_ColorTRANSPARENT);
            MSG_WARNING("Missing background (sr) config! Setting background to transparent.");
        }

        // Draw the background, if any
        if (!noSr && (!mSubpage.sr[0].bm.empty() || !mSubpage.sr[0].mi.empty() || haveImage(mSubpage.sr[0])))
        {
            MSG_DEBUG("Drawing a background image ...");
            TDrawImage dImage;
            dImage.setWidth(mSubpage.width);
            dImage.setHeight(mSubpage.height);
            dImage.setSr(mSubpage.sr);

            if (!TTPInit::isG5() && !mSubpage.sr[0].bm.empty())
            {
                MSG_DEBUG("Loading image " << mSubpage.sr[0].bm);
                sk_sp<SkData> rawImage = readImage(mSubpage.sr[0].bm);
                SkBitmap bm;

                if (rawImage)
                {
                    MSG_DEBUG("Decoding image BM ...");

                    if (!DecodeDataToBitmap(rawImage, &bm))
                    {
                        MSG_WARNING("Problem while decoding image " << mSubpage.sr[0].bm);
                    }
                    else if (!bm.empty())
                    {
                        dImage.setImageBm(bm);
                        SkImageInfo info = bm.info();
                        mSubpage.sr[0].bm_width = info.width();
                        mSubpage.sr[0].bm_height = info.height();
                        isImage = true;
                    }
                    else
                    {
                        MSG_WARNING("BM image " << mSubpage.sr[0].bm << " seems to be empty!");
                    }
                }
            }
            else if (TTPInit::isG5() && haveImage(mSubpage.sr[0]))
            {
                MSG_DEBUG("Loading G5 image(s) ...");

                SkBitmap bm;

                if (!tp5Image(&bm, mSubpage.sr[0], mSubpage.width, mSubpage.height))
                {
                    MSG_WARNING("Problem loading one or more images!");
                }
                else
                {
                    dImage.setImageBm(bm);
                    mSubpage.sr[0].bm_width = bm.info().width();
                    mSubpage.sr[0].bm_height = bm.info().height();
                    isImage = true;
                }
            }

            if (!mSubpage.sr[0].mi.empty())
            {
                MSG_DEBUG("Loading image " << mSubpage.sr[0].mi);
                sk_sp<SkData> rawImage = readImage(mSubpage.sr[0].mi);
                SkBitmap mi;

                if (rawImage)
                {
                    MSG_DEBUG("Decoding image MI ...");

                    if (!DecodeDataToBitmap(rawImage, &mi))
                    {
                        MSG_WARNING("Problem while decoding image " << mSubpage.sr[0].mi);
                    }
                    else if (!mi.empty())
                    {
                        dImage.setImageMi(mi);
                        SkImageInfo info = mi.info();
                        mSubpage.sr[0].mi_width = info.width();
                        mSubpage.sr[0].mi_height = info.height();
                        isImage = true;
                    }
                    else
                    {
                        MSG_WARNING("MI image " << mSubpage.sr[0].mi << " seems to be empty!");
                    }
                }
            }

            if (isImage)                                    // Do we have a background image?
            {                                               // Yes, then ...
                dImage.setSr(mSubpage.sr);                  // Initialize the image class

                if (!dImage.drawImage(&target))             // Draw ithe image and place it accordingly
                    return false;                           // Something went wrong! Return.

                if (!mSubpage.sr[0].te.empty())             // Do we have some text to draw?
                {                                           // Yes, then ...
                    if (!drawText(mSubpage, &target))       // Draw text and check for success.
                        return false;                             // Something went wrong! Return.
                }
#ifdef _OPAQUE_SKIA_
                if (mSubpage.sr[0].oo < 255 && mSubpage.sr[0].te.empty() && mSubpage.sr[0].bs.empty())
                    setOpacity(&target, mSubpage.sr[0].oo);
#endif

#ifdef _SCALE_SKIA_
                if (gPageManager && gPageManager->getScaleFactor() != 1.0)
                {
                    SkPaint paint;
                    int left, top;
                    SkImageInfo info = target.info();

                    paint.setBlendMode(SkBlendMode::kSrc);
                    paint.setFilterQuality(kHigh_SkFilterQuality);
                    // Calculate new dimension
                    double scaleFactor = gPageManager->getScaleFactor();
                    MSG_DEBUG("Using scale factor " << scaleFactor);
                    int lwidth = (int)((double)info.width() * scaleFactor);
                    int lheight = (int)((double)info.height() * scaleFactor);
                    int twidth = (int)((double)mSubpage.width * scaleFactor);
                    int theight = (int)((double)mSubpage.height * scaleFactor);
                    calcPosition(lwidth, lheight, &left, &top);
                    // Create a canvas and draw new image
                    sk_sp<SkImage> im = SkImage::MakeFromBitmap(target);

                    if (!allocPixels(twidth, theight, &target))
                    {
#if TESTMODE == 1
                        setScreenDone();
#endif
                        return;
                    }

                    target.eraseColor(TColor::getSkiaColor(mSubpage.sr[0].cf));
                    SkCanvas can(target, SkSurfaceProps());
                    SkRect rect = SkRect::MakeXYWH(left, top, lwidth, lheight);
                    can.drawImageRect(im, rect, &paint);
                    MSG_DEBUG("Scaled size of background image: " << left << ", " << top << ", " << lwidth << ", " << lheight);
                }
#endif
            }
        }

        if (!noSr && !mSubpage.sr[0].te.empty())
        {
            MSG_DEBUG("Drawing a text only on background image ...");

            if (drawText(mSubpage, &target))
                isImage = true;
        }

        // Check for a frame and draw it if there is one.
        if (!noSr && !mSubpage.sr[0].bs.empty())
        {
            if (drawFrame(mSubpage, &target))
                isImage = true;
        }

        if (!noSr && isImage)
        {
#ifdef _OPAQUE_SKIA_
            if (mSubpage.sr[0].oo < 255)
                setOpacity(&target, mSubpage.sr[0].oo);
#endif
        }

        mPageBackground = target;
    }

    return true;
}

void TSubPage::show()
{
    DECL_TRACER("TSubPage::show()");

    if (mSubpage.sr.empty())
    {
        MSG_ERROR("No page elements found for page " << mSubpage.name << "!");
        return;
    }

    if (!_setBackground)
    {
        if (gPageManager && gPageManager->getCallbackBG())
            _setBackground = gPageManager->getCallbackBG();
        else
        {
            MSG_WARNING("No callback \"setBackground\" was set!");
#if TESTMODE == 1
            setScreenDone();
#endif
            return;
        }
    }

    ulong handle = (mSubpage.pageID << 16) & 0xffff0000;
    bool noSr = mSubpage.sr.empty();
    bool isImage = false;

    if (!createPage())
        return;
    else
    {
        isImage = true;
#ifdef _OPAQUE_SKIA_
        if (mSubpage.sr[0].te.empty() && mSubpage.sr[0].bs.empty())
        {
            TBitmap image((unsigned char *)mPageBackground.getPixels(), mPageBackground.info().width(), mPageBackground.info().height());
            _setBackground(handle, image, mPageBackground.info().width(), mPageBackground.info().height(), TColor::getColor(mSubpage.sr[0].cf));
        }
#else
        if (mSubpage.sr[0].te.empty() && mSubpage.sr[0].bs.empty())
        {
            TBitmap image((unsigned char *)mPageBackground.getPixels(), mPageBackground.info().width(), mPageBackground.info().height());
            _setBackground(handle, image, mPageBackground.info().width(), mPageBackground.info().height(), TColor::getColor(mSubpage.sr[0].cf), mSubpage.sr[0].oo);
        }
#endif
    }

    if (!noSr && !mSubpage.sr[0].te.empty())
    {
        MSG_DEBUG("Drawing a text only on background image ...");

        if (drawText(mSubpage, &mPageBackground))
            isImage = true;
    }

    // Check for a frame and draw it if there is one.
    if (!noSr && !mSubpage.sr[0].bs.empty())
    {
        if (drawFrame(mSubpage, &mPageBackground))
            isImage = true;
    }

    if (!noSr && isImage)
    {
#ifdef _OPAQUE_SKIA_
        if (mSubpage.sr[0].oo < 255)
            setOpacity(&mPageBackground, mSubpage.sr[0].oo);
#endif
        TBitmap image((unsigned char *)mPageBackground.getPixels(), mPageBackground.info().width(), mPageBackground.info().height());
#ifdef _OPAQUE_SKIA_
        _setBackground(handle, image, mPageBackground.info().width(), mPageBackground.info().height(), TColor::getColor(mSubpage.sr[0].cf));
#else
        _setBackground(handle, image, mPageBackground.info().width(), mPageBackground.info().height(), TColor::getColor(mSubpage.sr[0].cf), mSubpage.sr[0].oo);
#endif
    }
    else if (!noSr && !isImage)
    {
        MSG_DEBUG("Calling \"setBackground\" with no image ...");
#ifdef _OPAQUE_SKIA_
        _setBackground(handle, TBitmap(), 0, 0, TColor::getColor(mSubpage.sr[0].cf));
#else
        _setBackground(handle, TBitmap(), 0, 0, TColor::getColor(mSubpage.sr[0].cf), mSubpage.sr[0].oo);
#endif
    }

    // Draw the buttons
    BUTTONS_T *button = TPageInterface::getButtons();

    while (button)
    {
        if (button->button)
        {
            MSG_DEBUG("Drawing button " << handleToString(button->button->getHandle()) << ": " << button->button->getButtonIndex() << " --> " << button->button->getButtonName());
            TPageInterface::registerListCallback<TSubPage>(button->button, this);
            button->button->registerCallback(_displayButton);
            button->button->regCallPlayVideo(_playVideo);
            button->button->setFonts(getFonts());
            button->button->setPalette(mPalette);
            button->button->createButtons();

            if (!noSr)
                button->button->setGlobalOpacity(mSubpage.sr[0].oo);

            if (mSubpage.resetPos != 0)
                button->button->resetButton();

            button->button->show();
        }

        button = button->next;
    }

    // Mark page as visible
    mVisible = true;

    if (mSubpage.collapsible)
        mSubpage.colState = COL_FULL;

    if (gPageManager && gPageManager->getPageFinished())
        gPageManager->getPageFinished()(handle);
}

/**
 * @brief TSubPage::setCollapsible - Sets a collapsible popup
 * The parameter \b cs defines the state of the popup. This can be one of the
 * following states:
 *      COL_CLOSED      If the popup was open, this hides the popup.
 *      COL_FULL        This expands the popup to it's full size.
 *      COL_SMALL       This puts the popup to a position where it looks like
 *                      truncated. The popup remains still open.
 *
 * The states \a COL_FULL and \a COL_SMALL mean an open popup. The position
 * depend on the configuration and is up to the designer. Usualy \a COL_FULL
 * meanst a popup is fully visible somewhere on the screen, while \a COL_SMALL
 * means that only a small part is visible. Putting the popup to one of this
 * 2 states starts also some animation.
 *
 * The state \a COL_CLOSED closes the popup and removes it completely from
 * screen. No animation will be started.
 *
 * This method will work only with collapsible popups and do nothing with other
 * types of popups.
 *
 * @param cs    Defines the state of the collapsible popup.
 */
void TSubPage::setCollapsible(COLLAPS_STATE_t cs, int offset)
{
    DECL_TRACER("TSubPage::setCollapsible(COLLAPS_STATE_t cs, int offset)");

    if (!isCollapsible() || mSubpage.colState == cs || !gPageManager)
        return;

    MSG_DEBUG("Setting popup " << handleToString(getHandle()) << " from " << mSubpage.colState << " to " << cs);
    ANIMATION_t ani;
    initAnimation(this, &ani);

    switch(cs)
    {
        case COL_SMALL:     // Set popup to collapsed but not closed.
            if (gPageManager->getSetSubViewAnimation())
                gPageManager->getSetSubViewAnimation()(getHandle(), ani);

            if (gPageManager->getCallMinimizeSubpage())
                gPageManager->getCallMinimizeSubpage()(getHandle(), offset);

            mSubpage.colState = COL_SMALL;
        break;

        case COL_FULL:
            if (mSubpage.colState == COL_CLOSED || !mVisible)
                gPageManager->showSubPage(mSubpage.pageID);
            else if (gPageManager->getCallMaximizeSubpage())
                gPageManager->getCallMaximizeSubpage()(getHandle(), offset);

            mSubpage.colState = COL_FULL;
        break;

        case COL_CLOSED:
            if (gPageManager->getCallDropSubPage())
                gPageManager->getCallDropSubPage()(getHandle(), mParent);

            mSubpage.colState = COL_CLOSED;
        break;
    }
}

SkBitmap& TSubPage::getBgImage()
{
    DECL_TRACER("TSubPage::getBgImage()");

    if (!mBgImage.empty())
        return mBgImage;

    bool haveBitmap = false;
    MSG_DEBUG("Creating image for subpage " << mSubpage.pageID << ": " << mSubpage.name);
    SkBitmap target;

    if (!allocPixels(mSubpage.width, mSubpage.height, &target))
        return mBgImage;

    target.eraseColor(TColor::getSkiaColor(mSubpage.sr[0].cf));
    // Draw the background, if any
    if (mSubpage.sr.size() > 0 && (!mSubpage.sr[0].bm.empty() || !mSubpage.sr[0].mi.empty() || haveImage(mSubpage.sr[0])))
    {
        TDrawImage dImage;
        dImage.setWidth(mSubpage.width);
        dImage.setHeight(mSubpage.height);
        dImage.setSr(mSubpage.sr);

        if (!TTPInit::isG5() && !mSubpage.sr[0].bm.empty())
        {
            MSG_DEBUG("Loading image " << mSubpage.sr[0].bm);
            sk_sp<SkData> rawImage = readImage(mSubpage.sr[0].bm);
            SkBitmap bm;

            if (rawImage)
            {
                MSG_DEBUG("Decoding image BM ...");

                if (!DecodeDataToBitmap(rawImage, &bm))
                {
                    MSG_WARNING("Problem while decoding image " << mSubpage.sr[0].bm);
                }
                else if (!bm.empty())
                {
                    dImage.setImageBm(bm);
                    SkImageInfo info = bm.info();
                    mSubpage.sr[0].bm_width = info.width();
                    mSubpage.sr[0].bm_height = info.height();
                    haveBitmap = true;
                }
                else
                {
                    MSG_WARNING("BM image " << mSubpage.sr[0].bm << " seems to be empty!");
                }
            }
        }
        else if (TTPInit::isG5() && haveImage(mSubpage.sr[0]))
        {
            SkBitmap bm;

            tp5Image(&bm, mSubpage.sr[0], mSubpage.width, mSubpage.height);
            SkImageInfo info = bm.info();
            mSubpage.sr[0].bm_width = info.width();
            mSubpage.sr[0].bm_height = info.height();
            dImage.setImageBm(bm);
            haveBitmap = true;
        }

        if (!mSubpage.sr[0].mi.empty())
        {
            MSG_DEBUG("Loading image " << mSubpage.sr[0].mi);
            sk_sp<SkData> rawImage = readImage(mSubpage.sr[0].mi);
            SkBitmap mi;

            if (rawImage)
            {
                MSG_DEBUG("Decoding image MI ...");

                if (!DecodeDataToBitmap(rawImage, &mi))
                {
                    MSG_WARNING("Problem while decoding image " << mSubpage.sr[0].mi);
                }
                else if (!mi.empty())
                {
                    dImage.setImageMi(mi);
                    SkImageInfo info = mi.info();
                    mSubpage.sr[0].mi_width = info.width();
                    mSubpage.sr[0].mi_height = info.height();
                    haveBitmap = true;
                }
                else
                {
                    MSG_WARNING("MI image " << mSubpage.sr[0].mi << " seems to be empty!");
                }
            }
        }

        if (haveBitmap)
        {
            dImage.setSr(mSubpage.sr);

            if (!dImage.drawImage(&target))
                return mBgImage;

            if (!mSubpage.sr[0].te.empty())
            {
                if (!drawText(mSubpage, &target))
                    return mBgImage;
            }

            if (mSubpage.sr[0].oo < 255 && mSubpage.sr[0].te.empty() && mSubpage.sr[0].bs.empty())
                setOpacity(&target, mSubpage.sr[0].oo);

#ifdef _SCALE_SKIA_
            size_t rowBytes = info.minRowBytes();
            size_t size = info.computeByteSize(rowBytes);
            SkImageInfo info = target.info();

            if (gPageManager && gPageManager->getScaleFactor() != 1.0)
            {
                SkPaint paint;
                int left, top;

                paint.setBlendMode(SkBlendMode::kSrc);
                paint.setFilterQuality(kHigh_SkFilterQuality);
                // Calculate new dimension
                double scaleFactor = gPageManager->getScaleFactor();
                MSG_DEBUG("Using scale factor " << scaleFactor);
                int lwidth = (int)((double)info.width() * scaleFactor);
                int lheight = (int)((double)info.height() * scaleFactor);
                int twidth = (int)((double)mSubpage.width * scaleFactor);
                int theight = (int)((double)mSubpage.height * scaleFactor);
                calcPosition(lwidth, lheight, &left, &top);
                // Create a canvas and draw new image
                sk_sp<SkImage> im = SkImage::MakeFromBitmap(target);

                if (!allocPixels(twidth, theight, &target))
                    return;

                target.eraseColor(TColor::getSkiaColor(mSubpage.sr[0].cf));
                SkCanvas can(target, SkSurfaceProps());
                SkRect rect = SkRect::MakeXYWH(left, top, lwidth, lheight);
                can.drawImageRect(im, rect, &paint);
                MSG_DEBUG("Scaled size of background image: " << left << ", " << top << ", " << lwidth << ", " << lheight);
            }
#endif
        }
    }

    if (mSubpage.sr.size() > 0 && !mSubpage.sr[0].te.empty())
    {
        MSG_DEBUG("Drawing a text only on background image ...");

        if (drawText(mSubpage, &target))
            haveBitmap = true;
    }

    // Check for a frame and draw it if there is one.
    if (!mSubpage.sr[0].bs.empty())
    {
        if (!drawBorder(&target, mSubpage.sr[0].bs, mSubpage.width, mSubpage.height, mSubpage.sr[0].cb))
        {
            if (drawFrame(mSubpage, &target))
                haveBitmap = true;
        }
    }

    if (haveBitmap)
    {
        if (mSubpage.sr[0].oo < 255)
            setOpacity(&target, mSubpage.sr[0].oo);

        mBgImage = target;
    }

    return mBgImage;
}

void TSubPage::drop()
{
    DECL_TRACER("TSubPage::drop()");

    stopTimer();

    if (mVisible && _callDropSubPage)
        _callDropSubPage((mSubpage.pageID << 16) & 0xffff0000, mParent);
#if TESTMODE == 1
    else
    {
        __success = true;
        setScreenDone();
    }
#endif

    // Set all elements of subpage invisible
    BUTTONS_T *bt = TPageInterface::getButtons();

    while (bt)
    {
        bt->button->hide();
        bt = bt->next;
    }

    mZOrder = -1;
    mVisible = false;

    if (mSubpage.collapsible)
        mSubpage.colState = COL_CLOSED;
}

void TSubPage::startTimer()
{
    DECL_TRACER("TSubPage::startTimer()");

    if (mSubpage.timeout <= 0 || mTimerRunning)
        return;

    try
    {
        mThreadTimer = std::thread([=, this] { runTimer(); });
        mThreadTimer.detach();
    }
    catch (std::exception& e)
    {
        MSG_ERROR("Error starting a timeout thread: " << e.what());
        return;
    }
}

void TSubPage::runTimer()
{
    DECL_TRACER("TSubPage::runTimer()");

    if (mTimerRunning)
        return;

    mTimerRunning = true;
    ulong tm = mSubpage.timeout * 100;
    ulong unit = 100;
    ulong total = 0;

    while (mTimerRunning && !prg_stopped && total < tm)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(unit));
        total += unit;
    }

    drop();
    mTimerRunning = false;
}

#ifdef _SCALE_SKIA_
void TSubPage::calcPosition(int im_width, int im_height, int *left, int *top, bool scale)
#else
void TSubPage::calcPosition(int im_width, int im_height, int *left, int *top)
#endif
{
    DECL_TRACER("TSubPage::calcPosition(int im_width, int im_height, int *left, int *top)");

    int nw = mSubpage.width;
    int nh = mSubpage.height;
#ifdef _SCALE_SKIA_
    if (scale && gPageManager && gPageManager->getScaleFactor() != 1.0)
    {
        nw = (int)((double)mSubpage.width * gPageManager->getScaleFactor());
        nh = (int)((double)mSubpage.height * gPageManager->getScaleFactor());
    }
#endif
    switch (mSubpage.sr[0].jb)
    {
        case 0: // absolute position
            *left = mSubpage.sr[0].bx;
            *top = mSubpage.sr[0].by;
#ifdef _SCALE_SKIA_
            if (scale && gPageManager && gPageManager->getScaleFactor() != 1.0)
            {
                *left = (int)((double)mSubpage.sr[0].bx * gPageManager->getScaleFactor());
                *left = (int)((double)mSubpage.sr[0].by * gPageManager->getScaleFactor());
            }
#endif
        break;

        case 1: // top, left
            *left = 0;
            *top = 0;
        break;

        case 2: // center, top
            *left = (nw - im_width) / 2;
            *top = 0;
        break;

        case 3: // right, top
            *left = nw - im_width;
            *top = 0;
        break;

        case 4: // left, middle
            *left = 0;
            *top = (nh - im_height) / 2;
        break;

        case 6: // right, middle
            *left = nw - im_width;
            *top = (nh - im_height) / 2;
        break;

        case 7: // left, bottom
            *left = 0;
            *top = nh - im_height;
        break;

        case 8: // center, bottom
            *left = (nw - im_width) / 2;
            *top = nh - im_height;
        break;

        case 9: // right, bottom
            *left = nw - im_width;
            *top = nh - im_height;
        break;

        default:    // center middle
            *left = (nw - im_width) / 2;
            *top = (nh - im_height) / 2;
    }

    if (*left < 0)
        *left = 0;

    if (*top < 0)
        *top = 0;
}

RECT_T TSubPage::getRegion()
{
    DECL_TRACER("TSubPage::getRegion()");
    return {mSubpage.left, mSubpage.top, mSubpage.width, mSubpage.height};
}

/**
 * This method is called indirectly from the GUI after a mouse click. If This
 * subpage matches the clicked coordinates, than the elements are tested. If
 * an element is found that matches the coordinates it gets the click. It
 * depends on the kind of element what happens.
 */
void TSubPage::doClick(int x, int y, bool pressed)
{
    DECL_TRACER("TSubPage::doClick(int x, int y)");

    BUTTONS_T *button = TPageInterface::getButtons();

    if (!button)
        return;

    // Find last button
    while (button && button->next)
        button = button->next;

    // Scan in reverse order
    while (button)
    {
        TButton *but = button->button;
        bool clickable = but->isClickable();
        MSG_DEBUG("Testing button " << but->getButtonIndex() << " (" << but->getButtonName() << "): " << (clickable ? "CLICKABLE" : "NOT CLICKABLE"));

        if (clickable && x > but->getLeftPosition() && x < (but->getLeftPosition() + but->getWidth()) &&
            y > but->getTopPosition() && y < (but->getTopPosition() + but->getHeight()))
        {
            MSG_DEBUG("Clicking button " << but->getButtonIndex() << ": " << but->getButtonName() << " to state " << (pressed ? "PRESS" : "RELEASE"));
            int btX = x - but->getLeftPosition();
            int btY = y - but->getTopPosition();

            if (but->doClick(btX, btY, pressed))
                break;
        }

        button = button->previous;
    }
}

void TSubPage::moveMouse(int x, int y)
{
    DECL_TRACER("TSubPage::moveMouse(int x, int y)");

    BUTTONS_T *button = TPageInterface::getButtons();

    if (!button)
        return;

    // Find last button
    while (button && button->next)
        button = button->next;

    // Scan in reverse order
    while (button)
    {
        TButton *but = button->button;

        if (but->getButtonType() != BARGRAPH && but->getButtonType() != JOYSTICK)
        {
            button = button->previous;
            continue;
        }

        bool clickable = but->isClickable();

        if (clickable && x > but->getLeftPosition() && x < (but->getLeftPosition() + but->getWidth()) &&
            y > but->getTopPosition() && y < (but->getTopPosition() + but->getHeight()))
        {
            int btX = x - but->getLeftPosition();
            int btY = y - but->getTopPosition();

            if (but->getButtonType() == BARGRAPH)
                but->moveBargraphLevel(btX, btY);
            else if (but->getButtonType() == JOYSTICK && !but->getLevelFuction().empty())
            {
                but->drawJoystick(btX, btY);
                but->sendJoystickLevels();
            }

            break;
        }

        button = button->previous;
    }
}
