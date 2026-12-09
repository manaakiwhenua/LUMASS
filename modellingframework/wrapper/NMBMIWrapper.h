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
 * NMBMIWrapper.h
 *
 *  Created on: 2020-04-30
 *      Author: Alex
 */

#ifndef NMBMIWRAPPER_H_
#define NMBMIWRAPPER_H_

#include <string>
#include <map>
#include <iostream>
#include <memory>

#include <QStringList>
#include <QList>

#include "pythonbmi.h"

#include "nmlog.h"
#include "NMMacros.h"
#include "NMProcess.h"
#include "NMItkDataObjectWrapper.h"

#include "nmbmiwrapper_export.h"

namespace bmi {
class PythonBMI;
}

template<class TInputImage, class TOutputImage, unsigned int Dimension=2>
class NMBMIWrapper_Internal;

class NMBMIWRAPPER_EXPORT NMBMIWrapper : public NMProcess
{
    Q_OBJECT
    Q_PROPERTY(QList<QStringList> KernelRadius READ getKernelRadius WRITE setKernelRadius)
    Q_PROPERTY(QString KernelShapeType READ getKernelShapeType WRITE setKernelShapeType)
    Q_PROPERTY(QStringList KernelShapeEnum READ getKernelShapeEnum)
    Q_PROPERTY(QString YamlConfigFileName READ getYamlConfigFileName WRITE setYamlConfigFileName)


public:

    //NMPropertyGetSet( OutputNames, QList<QStringList> )
    NMPropertyGetSet( KernelRadius, QList<QStringList> )
    NMPropertyGetSet( KernelShapeType, QString )
    NMPropertyGetSet( KernelShapeEnum, QStringList )


    enum NMBMIComponetType
    {
        NM_BMI_COMPONENT_TYPE_NATIVE,
        NM_BMI_COMPONENT_TYPE_PYTHON
    };

    NMBMIWrapper(QObject* parent=0);
    virtual ~NMBMIWrapper();

    template<class TInputImage, class TOutputImage, unsigned int Dimension>
    friend class NMBMIWrapper_Internal;

    QSharedPointer<NMItkDataObjectWrapper> getOutput(unsigned int idx);
    QSharedPointer<NMItkDataObjectWrapper> getOutput(const QString& name);
    void instantiateObject(void);

    void setNthInput(unsigned int numInput,
              QSharedPointer<NMItkDataObjectWrapper> imgWrapper, const QString& name);

    QString getYamlConfigFileName(){return mYamlConfigFileName;}
    void setYamlConfigFileName(const QString& YamlConfigFileName);

    void bmilog(int ilevel, const char* msg);

signals:
    void needPythonInterpreter(const QString& compName);
    void OutputNamesChanged(QList<QStringList> );

protected:
    void linkParameters(unsigned int step,
            const QMap<QString, NMModelComponent*>& repo);

    void reset(void);

    void parseYamlConfig();
    void initialiseBMILibrary();
    void updateSettings();
    void applySetting(const QString& key, const QString& value);
    void applyAuxVars(void);


    // will have mbIsSink in superclass (i.e. NMProcess)

    bool mbIsStreamable;
    bool mbIsThreadable; // no for python
    NMBMIComponetType mBMIComponentType;
    std::vector<int64_t> m_AuxIntData;
    std::vector<double_t> m_AuxDoubleData;

    std::shared_ptr<bmi::PythonBMI> mPtrBMILib;
    QString mComponentName;
    QString mComponentPath;
    QStringList mComponentPathList;
    QString mBMIClassName;

    QString mYamlConfigFileName;
    QString mParsedYamlConfigFileName;

    // component specific settings, i.e. the entries of the 'Settings' map
    // of the component's LumassBMIConfig section (evaluated, in file order)
    QList<QPair<QString, QString> > mComponentSettings;

    // auxiliary variables, i.e. the entries of the 'AuxVars' map of the
    // component's LumassBMIConfig section (evaluated, in file order);
    // passed on to the BMI object as values['auxVarAr'] and
    // settings['auxVarNames']
    QStringList mAuxVarNames;
    std::vector<double> mAuxVarValues;

    QList<QStringList> mKernelRadius;
    QString mKernelShapeType;
    QStringList mKernelShapeEnum;
};


#endif /* NMBMIWrapper_H_ */
