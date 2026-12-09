/******************************************************************************
* Created by Alexander Herzig
* Copyright 2025-2026 New Zealand Institute for Bioeconomy Science Limited
*
* This file is part of 'LUMASS', which is free software: you can redistribute
* it and/or modify it under the terms of the GNU General Public License as
* published by the Free Software Foundation, either version 3 of the License,
* or (at your option) any later version.
*
* This program is distributed in the hope that it will be useful,
* but WITHOUT ANY WARRANTY; without even the implied warranty of
* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
* GNU General Public License for more details.
*
* You should have received a copy of the GNU General Public License
* along with this program. If not, see <http://www.gnu.org/licenses/>.
********************************************************************************/

/******************************************************************************
 * Created by Alexander Herzig
 * Copyright 2020 Landcare Research New Zealand Ltd
 *
 * This file is part of 'LUMASS', which is free software: you can redistribute
 * it and/or modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation, either version 3 of the License,
 * or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 ******************************************************************************/
/*
 *  NMBMIWrapper.cpp
 *
 *  Created on: 2020-01-13
 *      Author: Alex
 */

#ifndef NM_ENABLE_LOGGER
#   define NM_ENABLE_LOGGER
#   include "nmlog.h"
#   undef NM_ENABLE_LOGGER
#else
#   include "nmlog.h"
#endif


#if defined _WIN32
    #define WINCALL __stdcall
    #include <windows.h>
    #include <strsafe.h>
    #include <libloaderapi.h>

    #pragma push_macro("GetCurrentTime")
    #undef GetCurrentTime

    #ifdef LUMASS_PYTHON
        #include "pythonbmi.h"
    #endif

    #include "NMBMIWrapper.h"
    #pragma pop_macro("GetCurrentTime")
#else
    #define WINCALL
    #include <dlfcn.h>

    #ifdef LUMASS_PYTHON
    #include "pythonbmi.h"
    #endif

    #include "NMBMIWrapper.h"
#endif

#include <string>
#include <stdlib.h>
#include <yaml-cpp/yaml.h>

#include <QFileInfo>
#include <QDir>

#ifdef LUMASS_PYTHON
#include "Python_wrapper.h"
#include <pybind11/numpy.h>
#endif

#include "itkProcessObject.h"
#include "otbImage.h"

#include "nmlog.h"
#include "NMMacros.h"
#include "NMMfwException.h"
#include "NMModelController.h"
#include "NMModelComponent.h"
#include "NMIterableComponent.h"

#include "itkProcessObject.h"
#include "otbImage.h"
#include "otbBMIModelFilter.h"

#include "nmbmiwrapper_export.h"

/*! Internal templated helper class linking to the core otb/itk filter
 *  by static methods.
 */
template<class TInputImage, class TOutputImage, unsigned int Dimension>
class NMBMIWrapper_Internal

{
public:
    typedef otb::Image<TInputImage, Dimension>  InImgType;
    typedef otb::Image<TOutputImage, Dimension> OutImgType;
    typedef typename otb::BMIModelFilter<InImgType, OutImgType>  FilterType;
    typedef typename FilterType::Pointer        FilterTypePointer;

    // more typedefs
    typedef typename InImgType::PixelType  InImgPixelType;
    typedef typename OutImgType::PixelType OutImgPixelType;

    typedef typename OutImgType::SpacingType      OutSpacingType;
    typedef typename OutImgType::SpacingValueType OutSpacingValueType;
    typedef typename OutImgType::PointType        OutPointType;
    typedef typename OutImgType::PointValueType   OutPointValueType;
    typedef typename OutImgType::SizeValueType    SizeValueType;

    static void createInstance(itk::ProcessObject::Pointer& otbFilter,
                               unsigned int numBands)
    {
        FilterTypePointer f = FilterType::New();
        otbFilter = f;
    }

    static void setNthInput(itk::ProcessObject::Pointer& otbFilter,
                            unsigned int numBands, unsigned int idx, itk::DataObject* dataObj, const QString& name)
    {
        FilterType* filter = dynamic_cast<FilterType*>(otbFilter.GetPointer());
        InImgType* img = dynamic_cast<InImgType*>(dataObj);
        if (img != nullptr)
        {
            if (!name.isEmpty())
            {
                filter->SetInput(name.toStdString(), dataObj);
            }
            filter->SetNthInput(idx, dataObj);
        }
        SetNthInputStandardTypeError
    }

    static itk::DataObject* getOutput(itk::ProcessObject::Pointer& otbFilter,
                                      unsigned int numBands, unsigned int idx)
    {
        FilterType* filter = dynamic_cast<FilterType*>(otbFilter.GetPointer());
        return dynamic_cast<OutImgType*>(filter->GetOutput(idx));
    }

    static itk::DataObject* getOutput(itk::ProcessObject::Pointer& otbFilter,
                                      unsigned int numBands, const QString& name)
    {
        FilterType* filter = dynamic_cast<FilterType*>(otbFilter.GetPointer());
        return filter->GetOutputByName(name.toStdString());
    }


    /*$<InternalRATGetSupport>$*/

    /*$<InternalRATSetSupport>$*/


    static void internalLinkParameters(itk::ProcessObject::Pointer& otbFilter,
                                       unsigned int numBands, NMProcess* proc,
                                       unsigned int step, const QMap<QString, NMModelComponent*>& repo)
    {
        NMDebugCtx("NMBMIWrapper_Internal", << "...");

        FilterType* f = dynamic_cast<FilterType*>(otbFilter.GetPointer());
        NMBMIWrapper* p =
                dynamic_cast<NMBMIWrapper*>(proc);
        // make sure we've got a valid filter object
        if (f == 0)
        {
            NMMfwException e(NMMfwException::NMProcess_UninitialisedProcessObject);
            e.setDescription("We're trying to link, but the filter doesn't seem to be initialised properly!");
            throw e;
            return;
        }

        /* do something reasonable here */
        bool bok;
        int givenStep = step;

        QVariant curYamlConfigFileNameVar = p->getParameter("YamlConfigFileName");
        std::string curYamlConfigFileName;
        if (curYamlConfigFileNameVar.isValid())
        {
            curYamlConfigFileName = curYamlConfigFileNameVar.toString().toStdString();
            f->SetYamlConfigFileName(curYamlConfigFileName);
            p->mParsedYamlConfigFileName = curYamlConfigFileNameVar.toString();

            QString YamlConfigFileNameProvN = QString("nm:YamlConfigFileName=\"%1\"").arg(curYamlConfigFileName.c_str());
            p->addRunTimeParaProvN(YamlConfigFileNameProvN);
        }

        step = p->mapHostIndexToPolicyIndex(givenStep, p->mInputComponents.size());
        std::vector<std::string> userIDs;
        QStringList currentInputs;
        QStringList inputNamesProvVal;
        if (step < p->mInputComponents.size())
        {
            currentInputs = p->mInputComponents.at(step);
            int cnt=0;
            foreach (const QString& input, currentInputs)
            {
                std::stringstream uid;
                uid << "L" << cnt;

                // double check whether name is provided as part inputspec
                std::string inputname;
                QStringList nameparts = input.split(":", Qt::SkipEmptyParts);
                if (nameparts.size() == 2)
                {
                    QVariant npvar = QVariant::fromValue(nameparts.at(1));

                    bool bOK = true;
                    int npnum = npvar.toInt(&bOK);

                    if (bOK == false)
                    {
                        inputname = npvar.toString().toStdString();
                    }
                }

                // in case the name is not provided with the inputspec, use the UserID instead
                QString inputCompName = p->getModelController()->getComponentNameFromInputSpec(input);
                NMModelComponent* comp = p->getModelController()->getComponent(inputCompName);

                if (!inputname.empty())
                {
                    userIDs.push_back(inputname);
                }
                else if (comp != nullptr)
                {
                    if (comp->processUserID().isEmpty())
                    {
                        userIDs.push_back(uid.str());
                    }
                    else
                    {
                        userIDs.push_back(comp->processUserID().toStdString());
                    }
                }
                else
                {
                    userIDs.push_back(uid.str());
                }
                inputNamesProvVal << QString(userIDs.back().c_str());
                ++cnt;
            }
        }
        f->SetInputNames(userIDs);
        QString inputNamesProvN = QString("nm:InputNames=\"%1\"").arg(inputNamesProvVal.join(' '));
        p->addRunTimeParaProvN(inputNamesProvN);


        QVariant curRadiusVar = p->getParameter("KernelRadius");
        if (curRadiusVar.isValid())
        {
           std::vector<int> vecRadius;
           QStringList curValVarList = curRadiusVar.toStringList();
           foreach(const QString& vStr, curValVarList)
           {
                int curRadius = vStr.toInt(&bok);
                if (bok)
                {
                    vecRadius.push_back(static_cast<int>(curRadius));
                }
                else
                {
                    NMMfwException e(NMMfwException::NMProcess_InvalidParameter);
                    e.setSource(p->parent()->objectName().toStdString());
                    e.setDescription("Invalid value for 'KernelRadius'!");
                    throw e;
                }
            }
            if (vecRadius.size() > 0)
            {
                f->SetKernelRadius(vecRadius);
            }
            QString radiusVarProvN = QString("nm:KernelRadius=\"%1\"").arg(curValVarList.join(' '));
            p->addRunTimeParaProvN(radiusVarProvN);
        }

        QVariant curKernelShapeVar = p->getParameter("KernelShapeType");
        std::string curKernelShape;
        if (curKernelShapeVar.isValid())
        {
            curKernelShape = curKernelShapeVar.toString().toStdString();
            f->SetKernelShape(curKernelShape);
            QString kernelShapeProvN = QString("nm:KernelShapeType=\"%1\"").arg(curKernelShape.c_str());
            p->addRunTimeParaProvN(kernelShapeProvN);
        }


        p->initialiseBMILibrary();
        p->updateSettings();

        if (p->m_AuxIntData.size() > 0)
        {
            f->SetAuxIntData(p->m_AuxIntData);
        }
        if (p->m_AuxDoubleData.size() > 0)
        {
            f->SetAuxDoubleData(p->m_AuxDoubleData);
        }

        /// DEPRECATED
        // pass on the wrapper object name, so the filter can fetch
        // associated python modules from the global module map
        //f->SetWrapperName(p->objectName().toStdString());

        // need to do this after initialisation, i.e.
        // after the yaml config for the BMI model has
        // been parsed
        f->SetIsStreamable(p->mbIsStreamable);
        f->SetIsThreadable(p->mbIsThreadable);

        NMModelController* ctrl = p->getModelController();
        f->SetWorkspacePath(ctrl->getSetting(QStringLiteral("Workspace")).toString().toStdString());
        if (p->mPtrBMILib.get() == nullptr)
        {
            NMErr("NMBMIWrapper", << "BMI library initialisation failed!");
            NMMfwException be(NMMfwException::NMProcess_UninitialisedProcessObject);
            be.setDescription("BMI library initialisation failed!");
            throw be;
        }

        // note setting outputnames is done by the filter 'f' itself once the
        // PyBMI module is set
        f->SetBMIModule(p->mPtrBMILib);
        p->setAuxDataIndex(f->GetAuxVarDataIndex());

        std::vector<std::string> voutnames = p->mPtrBMILib->GetOutputVarNames();
        QStringList curOutNames;
        for (int n=0; n < voutnames.size(); ++n)
        {
            curOutNames << voutnames[n].c_str();
        }

        QString outputNamesProvN = QString("nm:OutputNames=\"%1\"").arg(curOutNames.join(' '));
        p->addRunTimeParaProvN(outputNamesProvN);

        p->connect(ctrl, &NMModelController::signalModelStopped,
                   p, &NMBMIWrapper::reset);

        NMDebugCtx("NMBMIWrapper_Internal", << "done!");
    }
};

InstantiateObjectWrap( NMBMIWrapper, NMBMIWrapper_Internal )
SetNthInputWrap( NMBMIWrapper, NMBMIWrapper_Internal )
//stSetOutputNamesWrap( NMBMIWrapper, NMBMIWrapper_Internal )
GetOutputWrap( NMBMIWrapper, NMBMIWrapper_Internal )
GetOutputWrapByName( NMBMIWrapper, NMBMIWrapper_Internal )
LinkInternalParametersWrap( NMBMIWrapper, NMBMIWrapper_Internal )
/*$<RATGetSupportWrap>$*/
/*$<RATSetSupportWrap>$*/


NMBMIWrapper
::NMBMIWrapper(QObject* parent)
    : mPtrBMILib(nullptr)
{
    this->setParent(parent);
    this->setObjectName("NMBMIWrapper");
    this->mInputNumBands = 1;
    this->mParameterHandling = NMProcess::NM_USE_UP;

    mKernelShapeType = QString(tr("RECTANGULAR"));
    mKernelShapeEnum.clear();
    mKernelShapeEnum << "NO_KERNEL" << "RECTANGULAR" << "CIRCULAR";
    this->mAuxDataIdx = -1;

    mUserProperties.clear();
    mUserProperties.insert(QStringLiteral("NMInputComponentType"), QStringLiteral("InputPixelType"));
    mUserProperties.insert(QStringLiteral("NMOutputComponentType"), QStringLiteral("OutputPixelType"));
    mUserProperties.insert(QStringLiteral("OutputNumDimensions"), QStringLiteral("NumDimensions"));
    //mUserProperties.insert(QStringLiteral("OutputNames"), QStringLiteral("OutputNames"));
    mUserProperties.insert(QStringLiteral("YamlConfigFileName"), QStringLiteral("YamlConfigFileName"));
    mUserProperties.insert(QStringLiteral("KernelRadius"), QStringLiteral("KernelRadius"));
    //mUserProperties.insert(QStringLiteral("KernelShapeType"), QStringLiteral("KernelShape"));

}

void NMBMIWrapper::bmilog(int ilevel, const char* msg)
{
    if (this->mLogger == nullptr)
    {
        QString name = this->parent() != nullptr ?
                       this->parent()->objectName() : this->objectName();
        std::cerr << name.toStdString() << " - BMI ERROR: " << msg << std::endl;
        return;
    }

    const int alevel = ilevel;
    switch (alevel)
    {
    case 0:
    case 1: NMLogDebug(<< msg); break;
    case 2: NMLogInfo(<< msg ); break;
    case 3: NMLogWarn(<< msg ); break;
    case 4:
    case 5: NMLogError(<< msg); break;
    default: ;
    }
}

void
NMBMIWrapper::initialiseBMILibrary()
{
    // parse YAML for wrapper relevant settings
    this->parseYamlConfig();

#ifdef LUMASS_PYTHON
    bool bReloadPyModule = false;
    if (this->mBMIComponentType == NM_BMI_COMPONENT_TYPE_PYTHON)
    {
        if (this->parent() != nullptr)
        {
            //bReloadPyModule = this->mController->registerPythonRequest(this->parent()->objectName());
            if (    this->mPtrBMILib != nullptr
                 && !this->mPtrBMILib->mPyModule.is_none()
                 && this->mPtrBMILib->mPyModule.ptr() != nullptr
               )
            {
                bReloadPyModule = true;
            }
        }
    }

    if (mBMIComponentType == NM_BMI_COMPONENT_TYPE_PYTHON)
    {
        bmi::PythonBMI* pybmi = nullptr;
        if (mPtrBMILib == nullptr)
        {
            std::string compName = this->parent() != nullptr ? this->parent()->objectName().toStdString()
                                                         : this->objectName().toStdString();
            std::vector<std::string> pypath;
            foreach(const QString & pp, mComponentPathList)
            {
                pypath.push_back(pp.toStdString());
            }

            // strip the '.py' suffix from the component name (if any was provided)
            QFileInfo modinfo(mComponentName);
            std::string modulename = modinfo.baseName().toStdString();
            mPtrBMILib = std::make_shared<bmi::PythonBMI>(bmi::PythonBMI(modulename,
                                       pypath,
                                       mBMIClassName.toStdString(),
                                       compName));

            if (this->mLogger != nullptr)
            {
                //pybmi = static_cast<bmi::PythonBMI*>(mPtrBMILib.get());
                //if (pybmi != nullptr)
                if (mPtrBMILib != nullptr)
                {
                    //pybmi->setWrapLog(this, &NMBMIWrapper::bmilog);
                    mPtrBMILib->setWrapLog(this, &NMBMIWrapper::bmilog);
                }
            }
        }
        else
        {
            //pybmi = static_cast<bmi::PythonBMI*>(mPtrBMILib.get());
            //if (pybmi != nullptr)
            if (mPtrBMILib != nullptr)
            {
                mPtrBMILib->setReloadModule(bReloadPyModule);
            }
        }

        try
        {
            mPtrBMILib->Initialize(mYamlConfigFileName.toStdString());
        }
        catch(pybind11::cast_error& ce)
        {
            std::string msg = "Failed initialisation of '" + mComponentName.toStdString() + "': " + std::string(ce.what());
            NMLogError(<< msg);
            PythonBMIException be(msg.c_str());
            throw be;
        }
        catch(std::exception& e)
        {
            std::string msg = "Failed initialisation of '" + mComponentName.toStdString() + "': " + std::string(e.what());
            NMLogError(<< msg);
            PythonBMIException be(msg.c_str());
            throw be;
        }
    }
    else
#endif
    {
        if (mBMIComponentType == NM_BMI_COMPONENT_TYPE_NATIVE)
        {
            // init the native BMI library here
            NMLogInfo(<< "Oopsi - can't handle native libs yet :-(")
        }
    }
}


void
NMBMIWrapper::updateSettings()
{
    if (mController == nullptr)
    {
        return;
    }

    //if (this->mPtrBMILib == nullptr)
    //{
    //    return;
    //}

    //bmi::PythonBMI* pybmi = static_cast<bmi::PythonBMI*>(mPtrBMILib.get());
    //if (pybmi == nullptr)
    if (mPtrBMILib == nullptr)
    {
        NMLogError(<< "Failed forwarding model configuration settings to Python module!");
        return;
    }

    // component specific settings (s. parseYamlConfig) take precedence over
    // model-wide settings of the same name; the latter aren't even evaluated
    QStringList compKeys;
    for (const auto& cs : mComponentSettings)
    {
        compKeys << cs.first;
    }

    QStringList modelSettings = mController->getModelSettingsList();
    foreach(const QString& s, modelSettings)
    {
        if (compKeys.contains(s))
        {
            NMLogDebug(<< "model setting '" << s.toStdString()
                       << "' overridden by component setting");
            continue;
        }

        QString expr = mController->getSetting(s).toString();
        QString val = mController->processStringParameter(this, expr);
        this->applySetting(s, val);
    }

    for (const auto& cs : mComponentSettings)
    {
        this->applySetting(cs.first, cs.second);
    }

    this->applyAuxVars();
}

void
NMBMIWrapper::applyAuxVars(void)
{
    if (mAuxVarNames.isEmpty())
    {
        return;
    }

#ifdef LUMASS_PYTHON
    // auxiliary variables defined in the component's 'AuxVars' section
    // replace whatever the BMI object defined in its constructor; the
    // object's _init hook (s. otb::BMIModelFilter) may still adjust them
    try
    {
        py::object pyobj = mPtrBMILib->mPyObject;
        if (!py::hasattr(pyobj, "values") || !py::hasattr(pyobj, "settings"))
        {
            NMLogError(<< "Failed setting auxiliary variables: the BMI object "
                       << "doesn't provide 'values' and 'settings'!");
            return;
        }

        const py::ssize_t num = static_cast<py::ssize_t>(mAuxVarValues.size());
        py::array_t<double> ar(num);
        std::copy(mAuxVarValues.begin(), mAuxVarValues.end(), ar.mutable_data());

        py::list names;
        foreach(const QString& n, mAuxVarNames)
        {
            names.append(py::str(n.toStdString()));
        }

        const std::string arname = "auxVarAr";
        pyobj.attr("values")[py::str(arname)] = ar;
        pyobj.attr("settings")[py::str("auxVarNames")] = names;

        // keep the BMI grid info consistent, if the object provides it
        if (py::hasattr(pyobj, "valueGridRank"))
        {
            pyobj.attr("valueGridRank")[py::str(arname)] = py::int_(1);
        }
        if (py::hasattr(pyobj, "valueGridSize"))
        {
            pyobj.attr("valueGridSize")[py::str(arname)] = py::int_(num);
        }
        if (py::hasattr(pyobj, "valueGridShape"))
        {
            pyobj.attr("valueGridShape")[py::str(arname)] = py::make_tuple(num);
        }
    }
    catch (py::error_already_set& eas)
    {
        NMLogError(<< "Failed setting auxiliary variables: " << eas.what());
    }
#endif
}

void
NMBMIWrapper::applySetting(const QString& key, const QString& value)
{
    mPtrBMILib->SetSetting(key.toStdString(), value.toStdString());

    static const QStringList auxInputDataKeys = {"kernel_int_data", "kernel_float_data"};
    if (!auxInputDataKeys.contains(key))
    {
        return;
    }

    QString val = value.simplified();
    QStringList valList = val.split(' ', Qt::SkipEmptyParts);
    if (valList.size() < 2)
    {
        valList = val.split(',', Qt::SkipEmptyParts);
    }

    if (valList.size() > 0)
    {
        bool bok;
        if (key.contains("int"))
        {
            m_AuxIntData.clear();
            foreach(const QString& v, valList)
            {
                const int64_t ival = v.trimmed().toLongLong(&bok);
                if (bok)
                {
                    m_AuxIntData.push_back(ival);
                }
            }
        }
        else // must be of type float then
        {
            m_AuxDoubleData.clear();
            foreach(const QString& v, valList)
            {
                const double_t dval = v.trimmed().toDouble(&bok);
                if (bok)
                {
                    m_AuxDoubleData.push_back(dval);
                }
            }
        }
    }
}

void
NMBMIWrapper
::reset(void)
{
    if (this->mPtrBMILib != nullptr)
    {
        this->mPtrBMILib->Finalize();
    }

    NMProcess::reset();
}

NMBMIWrapper
::~NMBMIWrapper()
{
}

void
NMBMIWrapper::parseYamlConfig()
{
    QFileInfo fifo(this->mParsedYamlConfigFileName);
    if (!fifo.isReadable())
    {
        NMLogError(<< "Failed reading BMI model configuration from '"
                   << mYamlConfigFileName.toStdString() << "'!");
        return;
    }

    mComponentSettings.clear();
    mAuxVarNames.clear();
    mAuxVarValues.clear();

    // The BMI component's configuration is looked up in the following
    // (top-level) sections of the yaml file (first match wins):
    //   1. LumassBMIConfig_<UserID of the component>
    //   2. LumassBMIConfig_<objectName of the component>
    //   3. LumassBMIConfig   (legacy: one yaml file per BMI component)
    //
    // Only the selected section is evaluated, i.e. LUMASS expressions
    // ($[...]$) in other sections of the same file (e.g. the model's main
    // yaml file) are left alone.
    QStringList sections;
    NMModelComponent* host = qobject_cast<NMModelComponent*>(this->parent());
    if (host != nullptr)
    {
        if (!host->getUserID().isEmpty())
        {
            sections << QString("LumassBMIConfig_%1").arg(host->getUserID());
        }
        sections << QString("LumassBMIConfig_%1").arg(host->objectName());
    }
    sections << QStringLiteral("LumassBMIConfig");
    sections.removeDuplicates();

    // keys that configure the BMI component itself; component specific
    // settings that are passed on to the BMI object go into the nested
    // 'Settings' map, e.g.
    //
    //   LumassBMIConfig_ShrinkWhite:
    //     type: "bmi-python"
    //     ...
    //     Settings:
    //       MaxAge: '$[AuxVar:maxage:2]$'
    //     AuxVars:          # order = index in values['auxVarAr']
    //       maxwhite: '$[math: ...]$'
    //       whitecount: [0, '$[AuxWhiteGrow:whitecount:4]$']   # per step
    static const QStringList reservedKeys = {
        "type", "class_name", "library_name", "path",
        "issink", "streamable", "threadable"};
    static const QString settingsKey = QStringLiteral("Settings");
    static const QString auxVarsKey = QStringLiteral("AuxVars");

    auto evalStr = [this](const YAML::Node& node) -> QString
    {
        QString val = QString::fromStdString(node.as<std::string>());
        if (val.contains(QStringLiteral("$[")) && this->mController != nullptr)
        {
            val = this->mController->processStringParameter(this, val);
        }
        return val;
    };

    auto toBool = [](const QString& str, bool& bok) -> bool
    {
        static const QStringList trueVals = {"true", "yes", "on", "y", "1"};
        static const QStringList falseVals = {"false", "no", "off", "n", "0"};
        const QString s = str.trimmed().toLower();
        bok = trueVals.contains(s) || falseVals.contains(s);
        return trueVals.contains(s);
    };

    // iteration step index (0-based) used to pick per-step 'AuxVars' values;
    // as in NMProcess::linkInPipeline: the host's step or, if the host is
    // at step 1, the step of the host's host
    unsigned short curStep = 0;
    if (host != nullptr)
    {
        NMIterableComponent* ihost = qobject_cast<NMIterableComponent*>(host);
        if (ihost != nullptr && ihost->getIterationStep() > 1)
        {
            curStep = ihost->getIterationStep() - 1;
        }
        else if (host->getHostComponent() != nullptr && host->getHostComponent()->getIterationStep() > 1)
        {
            curStep = host->getHostComponent()->getIterationStep() - 1;
        }
    }

    try
    {
        YAML::Node configFile = YAML::LoadFile(mParsedYamlConfigFileName.toStdString());
        YAML::Node config;
        QString section;

        if (configFile.IsMap())
        {
            foreach(const QString& sec, sections)
            {
                if (configFile[sec.toStdString()])
                {
                    config = configFile[sec.toStdString()];
                    section = sec;
                    break;
                }
            }
        }

        if (section.isEmpty() || !config.IsMap())
        {
            NMLogError(<< "None of the BMI configuration sections '"
                       << sections.join("', '").toStdString() << "' found in '"
                       << mParsedYamlConfigFileName.toStdString() << "'!");
            return;
        }
        NMLogDebug(<< "using BMI configuration '" << section.toStdString()
                   << "' from '" << mParsedYamlConfigFileName.toStdString() << "'");

        // evaluates a single value or a list of values (-> comma separated)
        auto nodeToStr = [&evalStr](const YAML::Node& node, QString& val) -> bool
        {
            val.clear();
            if (node.IsScalar())
            {
                val = evalStr(node);
            }
            else if (node.IsSequence())
            {
                // e.g. kernel_float_data: [0.5, $[...]$, 3]
                QStringList items;
                for (std::size_t i=0; i < node.size(); ++i)
                {
                    if (node[i].IsScalar())
                    {
                        items << evalStr(node[i]);
                    }
                }
                val = items.join(',');
            }
            else if (!node.IsNull())
            {
                return false;
            }
            return true;
        };

        // evaluate the section's values
        QMap<QString, QString> reserved;
        for (YAML::const_iterator it = config.begin(); it != config.end(); ++it)
        {
            const QString key = QString::fromStdString(it->first.as<std::string>());
            const YAML::Node& node = it->second;

            if (key == settingsKey)
            {
                if (node.IsNull())
                {
                    continue;
                }
                if (!node.IsMap())
                {
                    NMLogError(<< section.toStdString() << ": '" << settingsKey.toStdString()
                               << "' must be a map of <name>: <value> pairs!");
                    continue;
                }

                for (YAML::const_iterator sit = node.begin(); sit != node.end(); ++sit)
                {
                    const QString skey = QString::fromStdString(sit->first.as<std::string>());
                    QString sval;
                    if (!nodeToStr(sit->second, sval))
                    {
                        NMLogWarn(<< section.toStdString() << ": ignored setting '" << skey.toStdString()
                                  << "' - only single values and lists are supported!");
                        continue;
                    }
                    mComponentSettings << qMakePair(skey, sval);
                    NMLogDebug(<< "component setting: " << skey.toStdString()
                               << " = " << sval.toStdString());
                }
            }
            else if (key == auxVarsKey)
            {
                if (node.IsNull())
                {
                    continue;
                }
                if (!node.IsMap())
                {
                    NMLogError(<< section.toStdString() << ": '" << auxVarsKey.toStdString()
                               << "' must be a map of <name>: <value> pairs!");
                    continue;
                }

                for (YAML::const_iterator ait = node.begin(); ait != node.end(); ++ait)
                {
                    const QString akey = QString::fromStdString(ait->first.as<std::string>());
                    QString aval;
                    bool bok = false;
                    double dval = 0;
                    // a list provides one value per iteration step (as other
                    // LUMASS parameters do, i.e. subject to the component's
                    // parameter handling policy); only the selected entry is
                    // evaluated
                    YAML::Node anode = ait->second;
                    if (anode.IsSequence() && anode.size() > 0)
                    {
                        const int idx = this->mapHostIndexToPolicyIndex(curStep, anode.size());
                        anode = anode[static_cast<std::size_t>(idx)];
                    }
                    if (anode.IsScalar())
                    {
                        aval = evalStr(anode).trimmed();
                        dval = aval.toDouble(&bok);
                    }
                    if (!bok)
                    {
                        NMMfwException me(NMMfwException::NMProcess_InvalidParameter);
                        me.setSource(this->objectName().toStdString());
                        me.setDescription(QString("%1: auxiliary variable '%2' doesn't "
                                                  "evaluate to a number ('%3')!")
                                          .arg(section).arg(akey).arg(aval).toStdString());
                        throw me;
                    }
                    if (mAuxVarNames.contains(akey))
                    {
                        NMLogWarn(<< section.toStdString() << ": duplicate auxiliary variable '"
                                  << akey.toStdString() << "' ignored!");
                        continue;
                    }
                    mAuxVarNames << akey;
                    mAuxVarValues.push_back(dval);
                    NMLogDebug(<< "aux var: " << akey.toStdString() << " = " << dval);
                }
            }
            else if (reservedKeys.contains(key))
            {
                QString val;
                if (!nodeToStr(node, val))
                {
                    NMLogError(<< section.toStdString() << ": invalid value for '"
                               << key.toStdString() << "'!");
                    continue;
                }
                reserved.insert(key, val);
            }
            else
            {
                // most likely a typo or a setting that should be under 'Settings'
                NMLogWarn(<< section.toStdString() << ": ignored unknown key '" << key.toStdString()
                          << "' - supported keys: " << reservedKeys.join(", ").toStdString()
                          << ", " << settingsKey.toStdString()
                          << ", " << auxVarsKey.toStdString()
                          << " (component specific settings go under '"
                          << settingsKey.toStdString() << ":')");
            }
        }

        std::string bmitype = reserved.value("type").toStdString();
        NMLogDebug(<< "type = " << bmitype);

        this->mBMIClassName = reserved.value("class_name");
        NMLogDebug(<< "class_name = " << mBMIClassName.toStdString());

        this->mComponentName = reserved.value("library_name");
        NMLogDebug(<< "library_name = " << mComponentName.toStdString());

        this->mComponentPath = reserved.value("path");
        NMLogDebug(<< "path = " << mComponentPath.toStdString());

        mComponentPathList.clear();
        QStringList tmpList = mComponentPath.split(QDir::listSeparator(), Qt::SkipEmptyParts);
        foreach(const QString & pathItem, tmpList)
        {
            QDir aDir(pathItem);
            if (aDir.isReadable())
            {
                mComponentPathList << pathItem;
            }
            else
            {
                NMLogError(<< "path: '" << pathItem.toStdString() << "' is not a readable path!");
                return;
            }
        }

        const QStringList boolKeys = {"issink", "streamable", "threadable"};
        bool* boolMembers[] = {&mIsSink, &mbIsStreamable, &mbIsThreadable};
        for (int b=0; b < boolKeys.size(); ++b)
        {
            if (reserved.contains(boolKeys.at(b)))
            {
                bool bok = false;
                const bool bval = toBool(reserved.value(boolKeys.at(b)), bok);
                if (bok)
                {
                    *boolMembers[b] = bval;
                }
                else
                {
                    NMLogError(<< section.toStdString() << ": invalid value for '"
                               << boolKeys.at(b).toStdString() << "': '"
                               << reserved.value(boolKeys.at(b)).toStdString()
                               << "' - expected true or false!");
                }
            }
            NMLogDebug(<< boolKeys.at(b).toStdString() << " = " << *boolMembers[b]);
        }

        if (bmitype.compare("bmi-python") == 0)
        {
            this->mBMIComponentType = NM_BMI_COMPONENT_TYPE_PYTHON;
        }
        else
        {
            this->mBMIComponentType = NM_BMI_COMPONENT_TYPE_NATIVE;
        }
    }
    catch(YAML::ParserException& pe)
    {
        NMLogError(<< pe.what());
    }
    catch(YAML::RepresentationException& re)
    {
        NMLogError(<< re.what());
    }
    catch(YAML::Exception& ye)
    {
        NMLogError(<< ye.what());
    }
}

void
NMBMIWrapper::setYamlConfigFileName(const QString &YamlConfigFileName)
{
    this->mYamlConfigFileName = YamlConfigFileName;

    emit nmChanged();
}
