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
 * BMIModelFilter.txx
 *
 *  Created on: 30/04/2020
 *      Author: alex
 *
 *  Please note that portions of this file have been copied from
 *  ITK's itkImageSource.hxx, which is subject to the copyright
 *  notice reproduced below
 */
/*=========================================================================
 *
 *  Copyright Insight Software Consortium
 *
 *  Licensed under the Apache License, Version 2.0 (the "License");
 *  you may not use this file except in compliance with the License.
 *  You may obtain a copy of the License at
 *
 *         http://www.apache.org/licenses/LICENSE-2.0.txt
 *
 *  Unless required by applicable law or agreed to in writing, software
 *  distributed under the License is distributed on an "AS IS" BASIS,
 *  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *  See the License for the specific language governing permissions and
 *  limitations under the License.
 *
 *=========================================================================*/
/*=========================================================================
 *
 *  Portions of this file are subject to the VTK Toolkit Version 3 copyright.
 *
 *  Copyright (c) Ken Martin, Will Schroeder, Bill Lorensen
 *
 *  For complete copyright, license and disclaimer of warranty information
 *  please refer to the NOTICE file at the top of the ITK source tree.
 *
 *=========================================================================*/


#ifndef __otbBMIModelFilter_txx
#define __otbBMIModelFilter_txx

#include "nmlog.h"
#include "otbBMIModelFilter.h"
#include <algorithm>
#include <map>
#include <cctype>

#include "itkConstNeighborhoodIterator.h"
#include "itkNeighborhoodAlgorithm.h"
#include "itkZeroFluxNeumannBoundaryCondition.h"
#include "itkOffset.h"
#include "itkImageRegionSplitterBase.h"
#include "itkImageRegionIterator.h"
#include "itkMultiThreader.h"
#include "itkImageRegionConstIterator.h"
#include "itkProgressReporter.h"
#include "itkExceptionObject.h"
#include "itkDataObject.h"
#include "itkImageSource.h"
#include "itkImportImageContainer.h"

#include "Python_wrapper.h"

#include <algorithm>
#include <typeindex>
#include <ctime>

class BMIModelException : public std::exception
{
public:
    BMIModelException(const char* msg)
    {
        _what = msg;
    }

    const char* what(void)
    {
        return _what.c_str();
    }

protected:
    std::string _what;
};

namespace otb {

template <class TInputImage, class TOutputImage>
BMIModelFilter<TInputImage, TOutputImage>
::BMIModelFilter()
     : m_IsStreamable(true),
       m_IsThreadable(false),
       m_NumOutputs(1),
       m_PixCount(0),
       m_NumNeighbourPixel(0),
       m_KernelShape("RECTANGULAR"),
       m_ImageBufferDimension(1),
       m_ImageRegionDimension(2),
       m_LPRName("LPR"),
       m_SRName("SR"),
       m_RegionValueType(0),
       //m_ActiveNeighborhoodSize(0),
       m_AuxIntDataSize(0),
       m_AuxDoubleDataSize(0),
       m_AuxVarDataIndex(-1),
       m_AuxVarArLen(0),
       m_AuxVarAr_Name("auxVarAr"),
       m_AuxVarNames_Name("auxVarNames"),
       m_KernelFunc(nullptr)
{
    this->SetNumberOfRequiredOutputs(m_NumOutputs);
    m_KernelRadius.Fill(0);
    m_KernelNumThreads = 1;
}

template <class TInputImage, class TOutputImage>
BMIModelFilter<TInputImage, TOutputImage>
::~BMIModelFilter()
{
}

template <class TInputImage, class TOutputImage>
void BMIModelFilter<TInputImage, TOutputImage>
::PrintSelf(std::ostream& os, itk::Indent indent) const
{
    Superclass::PrintSelf(os, indent);
    os << indent << "Hello, I am the BMIModelFilter!" << std::endl;
}

template <class TInputImage, class TOutputImage>
void
BMIModelFilter<TInputImage, TOutputImage>
::SetInputNames(const std::vector<std::string> &inputNames)
{
    m_InputNames.clear();
    m_InputNames = inputNames;
    this->SetNumberOfIndexedInputs(m_InputNames.size());

    this->Modified();
}

template <class TInputImage, class TOutputImage>
void
BMIModelFilter<TInputImage, TOutputImage>
::SetAuxIntData(const std::vector<int64_t>& intData)
{
    m_AuxIntData = intData;
    m_AuxIntDataSize = intData.size();
}

template <class TInputImage, class TOutputImage>
void
BMIModelFilter<TInputImage, TOutputImage>
::SetAuxDoubleData(const std::vector<double_t>& doubleData)
{
    m_AuxDoubleData = doubleData;
    m_AuxDoubleDataSize = doubleData.size();
}


template <class TInputImage, class TOutputImage>
void
BMIModelFilter<TInputImage, TOutputImage>
::SetBMIModule(const std::shared_ptr<bmi::PythonBMI>& bmiModule)
{
    if (bmiModule == nullptr)
    {
        NMProcErr(<< "bmi::PythonBMI module is NULL!");
        return;
    }

    // determine name of kernel function associated with this class
    m_BMIModule = bmiModule;
    NMProcDebug(<< ">>>>>>>>>>>> m_BMIModule::use_count()=" << m_BMIModule.use_count() << std::endl);
    m_KernelFuncName = m_BMIModule->mBMIClass + "_kfunc";
    m_InitFuncName = m_BMIModule->mBMIClass + "_init";
    m_FinalizeFuncName = m_BMIModule->mBMIClass + "_finalize";


    // set the number of outputs produced by
    // the configured BMI module
    m_NumOutputs = this->m_BMIModule->GetOutputItemCount();
    std::vector<std::string> outnames = this->m_BMIModule->GetOutputVarNames();
    if (m_NumOutputs < 1 || m_NumOutputs != outnames.size())
    {
        NMProcErr(<< "The number of output items does not match the number of "
                  << "output variables names!");
    }
    this->SetOutputNames(outnames);

    for (int oid=0; oid < m_NumOutputs; ++oid)
    {
        if (oid >= this->GetNumberOfIndexedOutputs())
        {
            this->SetNthOutput(oid, this->MakeOutput(oid));
        }
    }

    // init the number of output images
    this->m_NumOuputImages = m_NumOutputs;

    py::array_t<double> auxVarArPy = m_BMIModule->mPyObject.attr("values").attr("get")(py::cast(m_AuxVarAr_Name));
    int auxvarlen = 0;
    if (    !auxVarArPy.is_none()
         && auxVarArPy.ptr() != nullptr
       )
    {
        py::buffer_info binfo = auxVarArPy.request();
        if (binfo.ndim > 0 && binfo.size > 0)
        {
            auxvarlen = binfo.size;
        }
    }

    //double_t* auxVar = static_cast<double_t*>(m_BMIModule->GetValuePtr(m_AuxVarAr_Name));
    //const int gid = this->m_BMIModule->GetVarGrid(m_AuxVarAr_Name);

    //if (auxVar != nullptr)
    //if (gid >= 0)
    if (auxvarlen > 0)
    {
        time_t timestamp;
        struct tm* timeinfo;
        time(&timestamp);
        timeinfo = localtime(&timestamp);
        static char curTime[128];
        sprintf(curTime, "%.2d-%.2d-%.2dT%.2d-%.2d-%.2d",
                timeinfo->tm_year + 1900,
                timeinfo->tm_mon + 1,
                timeinfo->tm_mday,
                timeinfo->tm_hour,
                timeinfo->tm_min,
                timeinfo->tm_sec);
        std::string timeStr = curTime;

        // establish admin data structures
        //const int gid = this->m_BMIModule->GetVarGrid(m_AuxVarAr_Name);
        //if (gid >= 0)
        {
            m_AuxTable = otb::SQLiteTable::New();
            m_AuxTable->SetUseSharedCache(false);
            // the random suffix keeps runs below one second apart
            std::string tabName = m_WorkspacePath + "/" + this->m_BMIModule->mBMIClass + "_" +
                                  m_AuxVarAr_Name + "_stats_" + timeStr + "_" +
                                  m_AuxTable->GetRandomString(10) + ".ldb";
            if (m_AuxTable->CreateTable(tabName) == otb::SQLiteTable::ATCREATE_ERROR)
            {
                itkExceptionMacro(<< "Failed to create '" << tabName << "'!");
            }
            this->SetOutput("AuxTab", m_AuxTable);
            this->SetNthOutput(m_NumOutputs, m_AuxTable);
            this->m_AuxVarDataIndex = m_NumOutputs;
        }
    }
    else
    {
        this->m_AuxVarDataIndex = -1;
    }

    this->Modified();
}


template <class TInputImage, class TOutputImage>
TOutputImage* BMIModelFilter<TInputImage, TOutputImage>
::GetOutputByName(const std::string &name)
{
    OutputImageType* img = nullptr;
    for (int n=0; n < this->m_OutputNames.size(); ++n)
    {
        if (m_OutputNames[n].compare(name) == 0)
        {
            img = this->GetOutput(n);
            break;
        }
    }
    return img;
}

template <class TInputImage, class TOutputImage>
void
BMIModelFilter<TInputImage, TOutputImage>
::SetNthInput(itk::DataObject::DataObjectPointerArraySizeType num, itk::DataObject* input)
{
    InputImageType* img = dynamic_cast<InputImageType*>(input);

    if (img != nullptr)
    {
        int idx = num >= this->GetNumberOfIndexedInputs() ? this->GetNumberOfIndexedInputs(): num;
        if (idx > m_InputNames.size()-1)
        {
            std::stringstream imgnamestr;
            imgnamestr << "img" << idx;
            NMProcWarn(<< "Input:" << idx << " has no name assigned to it, so we'll use '"
                       << imgnamestr.str() << "' instead!");
            m_InputNames.push_back(imgnamestr.str());
        }
        Superclass::SetNthInput(idx, input);
    }
}

template <class TInputImage, class TOutputImage>
void BMIModelFilter<TInputImage, TOutputImage>
::CheckInputDataCongruence(void)
{
    int fstImg = 1;
    typename InputImageType::SizeValueType refSize[TInputImage::ImageDimension];
    for (int i=0; i < this->GetNumberOfIndexedInputs(); ++i)
    {
        InputImageType* img = dynamic_cast<InputImageType*>(this->GetIndexedInputs().at(i).GetPointer());
        if (img != 0)
        {
            if (fstImg == 1)
            {
                for (unsigned int d=0; d < TInputImage::ImageDimension; ++d)
                {
                    refSize[d] = img->GetLargestPossibleRegion().GetSize(d);
                }
                fstImg = 0;
            }
            else
            {
                for (unsigned int d=0; d < TInputImage::ImageDimension; ++d)
                {
                    if (refSize[d] != img->GetLargestPossibleRegion().GetSize(d))
                    {
                        NMProcErr(<< "Input images don't have the same size!");
                    }
                }
            }
        }
    }
}

template <class TInputImage, class TOutputImage>
void BMIModelFilter<TInputImage, TOutputImage>
::PrepareNeighbourhoodProcessing(void)
{
/*    // if we've got a shaped neighbourhood iterator,
    // determine the active offsets
    m_ActiveKernelIndices.clear();
    m_ActiveKernelIndices.resize(m_NumNeighbourPixel);
    if (m_NumNeighbourPixel)
    {
        typedef itk::Neighborhood<int, TInputImage::ImageDimension> NeighbourhoodType;
        NeighbourhoodType neigh;
        neigh.SetRadius(m_KernelRadius);

        typename NeighbourhoodType::OffsetType offset;
        int circ = 0;
        for (int p=0; p < m_NumNeighbourPixel; ++p)
        {
            offset = neigh.GetOffset(static_cast<typename NeighbourhoodType::NeighborIndexType>(p));
            double d2 = 0;
            for (int d=0; d < offset.GetOffsetDimension(); ++d)
            {
                d2 += ((offset[d]*m_Spacing[d]) * (offset[d]*m_Spacing[d]));
            }

            // calucate distances to pixel centre (in pixel)
            // and define cicular neighbourhood, if applicable
            const double dist = ::sqrt(d2);

            // note: for circular neighborhood, we create a square
            // neighborhood first, s. ::GenerateInputRequestedRegion(),
            // so that's why we can just test against the radius of the
            // first dimension

            // NOTE: the circular neighbourhood assumes, we've got
            //       square shaped pixels!

            if (m_KernelShape == "CIRCULAR")
            {
                if  (dist <= (m_KernelRadius[0] * m_Spacing[0]))
                {
                    m_ActiveKernelIndices[circ++] = p;
                    m_NeighbourDistance.push_back(static_cast<OutputImagePixelType>(dist));
                }
            }
            else
            {
                m_ActiveKernelIndices[p] = p;
                m_NeighbourDistance.push_back(static_cast<OutputImagePixelType>(dist));
            }
        }

        if (circ > 0)
        {
            m_ActiveKernelIndices.resize(circ);
        }

        m_ActiveNeighborhoodSize = m_ActiveKernelIndices.size();
        m_CentrePixelIndex = (m_ActiveNeighborhoodSize-1) / 2;
    }
    else
    {
        m_NeighbourDistance.push_back(static_cast<OutputImagePixelType>(0));
        m_CentrePixelIndex = 0;
        m_ActiveNeighborhoodSize = 1;
    }
*/
}

template <class TInputImage, class TOutputImage>
void BMIModelFilter<TInputImage, TOutputImage>
::GenerateInputRequestedRegion()
{
    if (!this->m_IsStreamable)
    {
        InputImageType* img = nullptr;
        for (int i=0; i < this->GetNumberOfIndexedInputs(); ++i)
        {
            img = dynamic_cast<InputImageType*>(
                        this->GetIndexedInputs().at(i).GetPointer());
            if (img != nullptr)
            {
                img->SetRequestedRegionToLargestPossibleRegion();
            }
        }
    }
    else
    {
        Superclass::GenerateInputRequestedRegion();
    }

    // if we don't want to process pixel neighbourhoods,
    // we don't need to pad the input stream region
    if (m_KernelShape.compare("NO_KERNEL") == 0)
    {
        return;
    }

    // when we're working on a circular neighbourhood,
    // we make sure the fetched neighbourhood is square
    // rather than only rectangular; thereby, we're taking
    // the biggest radius across all dimension to determine
    // the size of the square;
    if (m_KernelShape.compare("CIRCULAR") == 0)
    {
        int maxRadius = 0;
        for (int d=0; d < m_KernelRadius.GetSizeDimension(); ++d)
        {
            maxRadius = m_KernelRadius[d] > maxRadius ? m_KernelRadius[d] : maxRadius;
        }
        for (int d=0; d < m_KernelRadius.GetSizeDimension(); ++d)
        {
            m_KernelRadius[d] = maxRadius;
        }
    }

    // determine kernel size
    m_NumNeighbourPixel = 1;
    for (int d=0; d < m_KernelRadius.GetSizeDimension(); ++d)
    {
        if (m_KernelRadius[d] > 0)
        {
            m_NumNeighbourPixel *= (m_KernelRadius[d] * 2 + 1);
        }
    }
    m_NumNeighbourPixel = m_NumNeighbourPixel == 1 ? 0 : m_NumNeighbourPixel;


    // no need to pad the input requested region,
    // if we're not operating on a kernel
    if (m_NumNeighbourPixel == 0)
    {
        return;
    }

    for (int ip=0; ip < this->GetNumberOfIndexedInputs() && this->m_IsStreamable; ++ip)
    {
        InputImageType* inputPtr = dynamic_cast<InputImageType*>(
                    this->GetIndexedInputs().at(ip).GetPointer());

        if (inputPtr == 0)
        {
            continue;
        }

        // get a copy of the input requested region (should equal the output
        // requested region)
        typename TInputImage::RegionType inputRequestedRegion;
        inputRequestedRegion = inputPtr->GetRequestedRegion();

        // pad the input requested region by the operator radius
        SizeType radius;
        for (int r=0; r < m_KernelRadius.GetSizeDimension(); ++r)
        {
            radius[r] = m_KernelRadius[r];
        }
        inputRequestedRegion.PadByRadius( radius );

        // crop the input requested region at the input's largest possible region
        if ( inputRequestedRegion.Crop(inputPtr->GetLargestPossibleRegion()) )
        {
            inputPtr->SetRequestedRegion( inputRequestedRegion );
        }
        else
        {
            // Couldn't crop the region (requested region is outside the largest
            // possible region).  Throw an exception.

            // store what we tried to request (prior to trying to crop)
            inputPtr->SetRequestedRegion( inputRequestedRegion );

            // build an exception
            itk::InvalidRequestedRegionError e(__FILE__, __LINE__);
            e.SetLocation(ITK_LOCATION);
            e.SetDescription("Requested region is (at least partially) outside the largest possible region.");
            e.SetDataObject(inputPtr);
            throw e;
        }
    }
}

template <class TInputImage, class TOutputImage>
void BMIModelFilter<TInputImage, TOutputImage>
::SetBMIImageValue(const std::string &bmiName, const std::type_index typeInfo,
                   size_t *numPixel, size_t *rank, size_t* shape,
                   SpacingValueType* spacing, OriginValueType* origin, void* buf)
{
    const std::string bmiTypeName = bmiName + " type";
    const std::string bmiItemSizeName = bmiName + " itemsize";
    const std::string bmiGridSizeName = bmiName + " gridsize";
    const std::string bmiGridSpacingName = bmiName + " gridspacing";
    const std::string bmiGridRankName = bmiName + " gridrank";
    const std::string bmiGridShapeName = bmiName + " gridshape";
    const std::string bmiGridOriginName = bmiName + " gridorigin";

    // spciyfing the rank property first as PyBMIModel is using that info to
    // size the value arrays (ie whether for region or image buffer)
    this->m_BMIModule->SetValue(bmiGridRankName, static_cast<void*>(rank));

    // setting type info only for image buffers, not for processing region information
    if (buf != nullptr)
    {
        std::string tn;
        if (typeInfo.hash_code() == typeid(float).hash_code())
        {
            tn = "float";
            this->m_BMIModule->SetValue(bmiTypeName, static_cast<void*>(const_cast<char*>(tn.c_str())));

            size_t fsize = sizeof(float);
            this->m_BMIModule->SetValue(bmiItemSizeName, static_cast<void*>(&fsize));
        }
        else if (typeInfo.hash_code() == typeid(double).hash_code())
        {
            tn = "double";
            this->m_BMIModule->SetValue(bmiTypeName, static_cast<void*>(const_cast<char*>(tn.c_str())));

            size_t dsize = sizeof(double);
            this->m_BMIModule->SetValue(bmiItemSizeName, static_cast<void*>(&dsize));
        }
        else if (typeInfo.hash_code() == typeid(int).hash_code())
        {
            tn = "int";
            this->m_BMIModule->SetValue(bmiTypeName, static_cast<void*>(const_cast<char*>(tn.c_str())));

            size_t isize = sizeof(int);
            this->m_BMIModule->SetValue(bmiItemSizeName, static_cast<void*>(&isize));
        }
        else if (typeInfo.hash_code() == typeid(long).hash_code())
        {
            tn = "long";
            this->m_BMIModule->SetValue(bmiTypeName, static_cast<void*>(const_cast<char*>(tn.c_str())));

            size_t lsize = sizeof(long);
            this->m_BMIModule->SetValue(bmiItemSizeName, static_cast<void*>(&lsize));
        }
        else if (typeInfo.hash_code() == typeid(long long).hash_code())
        {
            tn = "long long";
            this->m_BMIModule->SetValue(bmiTypeName, static_cast<void*>(const_cast<char*>(tn.c_str())));

            size_t llsize = sizeof(long long);
            this->m_BMIModule->SetValue(bmiItemSizeName, static_cast<void*>(&llsize));
        }
    }

    this->m_BMIModule->SetValue(bmiGridSizeName, static_cast<void*>(numPixel));
    this->m_BMIModule->SetValue(bmiGridShapeName, static_cast<void*>(shape));
    this->m_BMIModule->SetValue(bmiGridSpacingName, static_cast<void*>(spacing));
    this->m_BMIModule->SetValue(bmiGridOriginName, static_cast<void*>(origin));
    this->m_BMIModule->SetValue(bmiName, buf);
}


template <class TInputImage, class TOutputImage>
void BMIModelFilter<TInputImage, TOutputImage>
::ConnectData(const OutputImageRegionType & outputWorkRegion)
{
    // populate settings for larget possible region and stream region
    this->SetBMIRegionValue("LPR", &m_NumLPRPixels, &m_ImageRegionDimension,
                            m_LPRSize, m_LPRIndex);

    this->SetBMIRegionValue("SR", &m_NumStreamRegPixels, &m_ImageRegionDimension,
                            m_StreamRegSize, m_StreamRegIndex);


    // process image admin info last as it relies in part on the
    // correct dimension information provided by the region admin info
    std::vector<std::string> bmiInputNames = this->m_BMIModule->GetInputVarNames();
    std::string pybmiClassName = this->m_BMIModule->mBMIClass;
    m_InputNumPix.clear();
    int inputs_cnt = 0;
    for (int in=0; in < m_InputNames.size(); ++in)
    {
        if (std::find(bmiInputNames.begin(), bmiInputNames.end(), m_InputNames.at(in)) != bmiInputNames.end())
        {
            InputImageType* inImg = const_cast<InputImageType*>(this->GetInput(in));
            InputImageRegionType bufReg = inImg->GetBufferedRegion();
            m_InputNumPix.push_back(bufReg.GetNumberOfPixels());
            InputImagePixelType* inbuf = inImg->GetBufferPointer();
            const std::type_index vtypeInfo = typeid(InputImagePixelType);

            /// ToDo: double check: do we need a static_cast<void*>(inbuf) here instead?
            this->SetBMIImageValue(m_InputNames.at(in), vtypeInfo,
                              &m_InputNumPix[in], &m_ImageBufferDimension,
                              &m_InputNumPix[in], m_LPRSpacing, m_LPROrigin,
                              static_cast<void*>(inbuf));
            ++inputs_cnt;
        }
    }

    if (    inputs_cnt != m_InputNames.size()
         || inputs_cnt != bmiInputNames.size()
       )
    {
        itkExceptionMacro(<< "Mismatch between PyBMIModel's input names and "
                          << "'" << pybmiClassName << "''s "
                          << "'inputNames' array!");
    }

    std::vector<std::string> outNames = this->m_BMIModule->GetOutputVarNames();
    m_OutputNumPix.clear();
    for (int out=0; out < outNames.size(); ++out)
    {
        // only set output buffers for those variables that are not inputs
        // at the same time because have been set already in 'input loop' above
        if (std::find(bmiInputNames.begin(), bmiInputNames.end(), outNames.at(out)) == bmiInputNames.end())
        {
            if (out < this->GetNumberOfOutputs())
            {
                OutputImageType* outImg = this->GetOutput(out);
                OutputImageRegionType outReg = outImg->GetBufferedRegion();
                m_OutputNumPix.push_back(outReg.GetNumberOfPixels());
                OutputImagePixelType* outbuf = outImg->GetBufferPointer();
                const std::type_index outTypeInfo = typeid(OutputImagePixelType);

                this->SetBMIImageValue(outNames.at(out), outTypeInfo,
                                  &m_OutputNumPix[out], &m_ImageBufferDimension,
                                  &m_OutputNumPix[out], m_LPRSpacing, m_LPROrigin,
                                  static_cast<void*>(outbuf));
            }
        }
    }

    this->m_BMIModule->SetValue("kernel_int_data", static_cast<void*>(m_AuxIntData.data()));
    this->m_BMIModule->SetValue("kernel_int_data gridrank", static_cast<void*>(&m_ImageBufferDimension));
    this->m_BMIModule->SetValue("kernel_int_data gridsize", static_cast<void*>(&m_AuxIntDataSize));
    this->m_BMIModule->SetValue("kernel_int_data gridshape", static_cast<void*>(&m_AuxIntDataSize));

    this->m_BMIModule->SetValue("kernel_double_data", static_cast<void*>(m_AuxDoubleData.data()));
    this->m_BMIModule->SetValue("kernel_double_data gridrank", static_cast<void*>(&m_ImageBufferDimension));
    this->m_BMIModule->SetValue("kernel_double_data gridsize", static_cast<void*>(&m_AuxDoubleDataSize));
    this->m_BMIModule->SetValue("kernel_double_data gridshape", static_cast<void*>(&m_AuxDoubleDataSize));
}

template <class TInputImage, class TOutputImage>
void BMIModelFilter<TInputImage, TOutputImage>
::SetBMIRegionValue(const std::string& bmiName, size_t* numPixel,
                    size_t* rank, uint64_t *shape, int64_t *index)
{
    const std::string bmiRegionRankName = bmiName  + " gridrank";
    const std::string bmiRegionSizeName = bmiName  + " gridsize";
    const std::string bmiRegionShapeName = bmiName + " gridshape";
    const std::string bmiRegionIndexName = bmiName + " gridindex";
    const std::string bmiRegionSpacingName = bmiName + " gridspacing";

    // add the 'value buffer' first to 'register' the region name
    // There's no real value array for the regions! We just set a dummy value here
    // so the number of items in all 'admin' dictionaries in the BMI class are the same
    // (as we this is important for retreiving the appropriate 'proper' image
    // value array through the BMI interface!
    this->m_BMIModule->SetValue(bmiName, static_cast<void*>(&m_RegionValueType));


    // we provide the rank information before other attributes as it will inform
    // the size of 1D arrays for the other properties to be set up
    this->m_BMIModule->SetValue(bmiRegionRankName, static_cast<void*>(rank));
    this->m_BMIModule->SetValue(bmiRegionSizeName, static_cast<void*>(numPixel));
    this->m_BMIModule->SetValue(bmiRegionShapeName, static_cast<void*>(shape));
    this->m_BMIModule->SetValue(bmiRegionIndexName, static_cast<void*>(index));
    this->m_BMIModule->SetValue(bmiRegionSpacingName, static_cast<void*>(m_LPRSpacing));
}

template <class TInputImage, class TOutputImage>
void BMIModelFilter<TInputImage, TOutputImage>
::AllocateOutputs()
{
    // double check whether variables are input and output at the same time,
    // i.e. are going to be processed in-place (overwritten); those vars are
    // don't have to be allocated again and are grafted onto  the output
    // instead

    std::vector<std::string> bmiInputNames = this->m_BMIModule->GetInputVarNames();
    std::vector<std::string> outNames = this->m_BMIModule->GetOutputVarNames();
    for (int i=0; i < outNames.size(); ++i)
    {
        auto it = std::find(bmiInputNames.begin(), bmiInputNames.end(), outNames.at(i));
        if (it == bmiInputNames.end())
        {
            OutputImageType* outImg = this->GetOutput(i);
            outImg->SetBufferedRegion(outImg->GetRequestedRegion());
            //if (m_NumNeighbourPixel > 0)
            //{
            //    outImg->Allocate(true);
            //}
            //else
            {
                outImg->Allocate();
            }
        }
    }
}

template <class TInputImage, class TOutputImage>
void BMIModelFilter<TInputImage, TOutputImage>
::GenerateData(void)
{
    // run the model
    if (this->m_BMIModule == nullptr)
    {
        NMProcErr(<< "BMI module is NULL!");
        BMIModelException be("BMI module is NULL!");
        throw be;
        return;
    }

    this->CheckInputDataCongruence();
    this->AllocateOutputs();


    // -----------------------------------------------
    // define some region and other info

    OutputImageType* out = this->GetOutput(0);
    m_StreamRegion = out->GetRequestedRegion();
    m_NumStreamRegPixels = m_StreamRegion.GetNumberOfPixels();
    m_LargestPossibleRegion = out->GetLargestPossibleRegion();
    m_NumLPRPixels = m_LargestPossibleRegion.GetNumberOfPixels();
    m_ImageRegionDimension = OutputImageType::ImageDimension;

    for (int d=0; d < m_ImageRegionDimension; ++d)
    {
        m_LPRSize[d] = m_LargestPossibleRegion.GetSize(d);
        m_LPRIndex[d] = m_LargestPossibleRegion.GetIndex(d);
        m_LPRSpacing[d] = out->GetSpacing()[d];
        m_LPROrigin[d] = out->GetOrigin()[d];

        m_StreamRegIndex[d] = m_StreamRegion.GetIndex(d);
        m_StreamRegSize[d] = m_StreamRegion.GetSize(d);
    }

    this->ConnectData(m_StreamRegion);

    try
    {
        // get a pointer to the kernel function, if required
        if (    m_KernelShape.compare("NO_KERNEL") != 0
             && m_NumNeighbourPixel > 0
           )
        {

            // get kernel function pointer
            py::module_ module = py::module_::import(m_BMIModule->mPyModuleName.c_str());
            py::object addr = module.attr(m_KernelFuncName.c_str()).attr("address");
            if (addr.is_none())
            {
                BMIModelException be((m_KernelFuncName + " callback function is not defined!").c_str());
                throw be;
            }
            m_KernelFunc = (kfunc_type)addr.cast<uint64_t>();
        }
    }
    catch (py::cast_error& ce)
    {
        NMProcErr(<< ce.what());
        itkExceptionMacro(<< ce.what());
    }
    catch (py::error_already_set& eas)
    {
        NMProcErr(<< eas.what());
        itkExceptionMacro(<< eas.what());
    }
    catch (std::exception& se)
    {
        NMProcErr(<< se.what());
        itkExceptionMacro(<< se.what());
    }
    catch(...)
    {
        NMProcErr(<< "Unknown error in PyBMIModel!");
        itkExceptionMacro(<< "Unknown error in PyBMIModel!");
    }

    // ----------------------------------------------
    // note this function prepares internal data used
    // for both sequential and/or multi-threaded processing
    this->BeforeThreadedGenerateData();

    // ----------------------------------------------
    //multi- or single-threaded implementation

    if (this->m_KernelFunc != nullptr && this->m_IsThreadable)
    {
        ThreadStruct str;
        str.Filter = this;

        // Get an output image pointer
        const OutputImageType *outputPtr = this->GetOutput();
        const itk::ImageRegionSplitterBase * splitter = this->GetImageRegionSplitter();
        const unsigned int validThreads = splitter->GetNumberOfSplits( outputPtr->GetRequestedRegion(), this->GetNumberOfThreads() );

        this->GetMultiThreader()->SetNumberOfThreads( validThreads );
        this->GetMultiThreader()->SetSingleMethod(this->ThreaderCallback, &str);

        // multithread the execution
        // note: release the GIL while the kernel threads are running; otherwise
        // any kernel function that needs the GIL (e.g. numba's lazy per-thread
        // initialisation of the np.random state) deadlocks, since this thread
        // would hold it while waiting for the kernel threads to finish;
        // (RunKernelFunc doesn't access any Python objects)
        {
            std::unique_ptr<py::gil_scoped_release> nogil;
            if (Py_IsInitialized() && PyGILState_Check())
            {
                nogil.reset(new py::gil_scoped_release());
            }
            this->GetMultiThreader()->SingleMethodExecute();
        }
    }
    else
    {
        this->SingleThreadedGenerateData();
    }

    // keep track of how much of the image(s) has been processed already
    m_PixCount += m_NumStreamRegPixels;

    // ----------------------------------------------
    // evaluate 'persistent' data generated during
    // sequential and/or multithreaded processing
    this->AfterThreadedGenerateData();
}

template <class TInputImage, class TOutputImage>
void
BMIModelFilter<TInputImage, TOutputImage>
::SingleThreadedGenerateData(void)
{
    // here we rely on parallel processing implemented in the
    // model itself

    if (    //m_KernelShape.compare("NO_KERNEL") == 0
         m_NumNeighbourPixel == 0
         || m_KernelFunc == nullptr
       )
    {
        this->m_BMIModule->Update();

        // update output BufferedRegion

        // fetch  the output data from the m_BMIModule
        using ImportContainerType = itk::ImportImageContainer<OutputImageSizeValueType, OutputImagePixelType>;
        using ImportContainerPointer = typename ImportContainerType::Pointer;

        OutputImageType* out;
        std::vector<std::string> outnames = this->m_BMIModule->GetOutputVarNames();
        for(int i=0; i < outnames.size(); ++i)
        {
            out = this->GetOutput(i);
            out->SetBufferedRegion(out->GetRequestedRegion());

            const int gid = this->m_BMIModule->GetVarGrid(outnames[i]);
            const int gsize = this->m_BMIModule->GetGridSize(gid);
            OutputImagePixelType* bmibuf = static_cast<OutputImagePixelType*>(this->m_BMIModule->GetValuePtr(outnames[i]));

            // graft the output data from the m_BMIModule onto the output image
            ImportContainerPointer pixCont = ImportContainerType::New();
            pixCont->SetImportPointer(bmibuf, static_cast<OutputImageSizeValueType>(gsize), false);
            out->SetPixelContainer(pixCont);
        }

    }
    else if (m_KernelFunc != nullptr)
    {
        this->RunKernelFunc(m_StreamRegion, 0);
    }
}

template <class TInputImage, class TOutputImage>
void
BMIModelFilter<TInputImage, TOutputImage>
::RunKernelFunc(const OutputImageRegionType &outputRegionForThread, itk::ThreadIdType threadId)
{
    const uint64_t numPixel = outputRegionForThread.GetNumberOfPixels();
    const int numInputs = this->GetNumberOfIndexedInputs();
    const int numOutputs = m_NumOuputImages;

    //OutputImagePixelType* out_nhbufCont[numOutputs];
    //OutputNeighborhoodType out_nhCont[numOutputs];
    OutputImagePixelType* outbuf = new OutputImagePixelType[numOutputs];

    //InputImagePixelType* in_nhbufCont[numInputs];
    InputImagePixelType** in_nhbufCont = new InputImagePixelType*[numInputs];
    //InputNeighborhoodType in_nhCont[numInputs];
    InputNeighborhoodType* in_nhCont = new InputNeighborhoodType[numInputs];
    
    //int64_t* outPixIndex = new int64_t[TInputImage::ImageDimension];
    std::vector<int64_t> outPixIndex(TInputImage::ImageDimension, 0);

    //NMProcInfo(<< "::RuKernelFunc() ...");
    try
    {
        // ----------------------------------
        // setup image/kernel iterators

        const InputImageType* inImg = this->GetInput(0);

        itk::ProgressReporter progress(this, threadId, numPixel);

        std::vector<InputImageType*> inImgVec;
        std::vector<OutputImageType*> outImgVec;
        std::vector<InputNeighborhoodIterator> inIterVec;
        //std::vector<OutputNeighborhoodIterator> outIterVec;
        std::vector<OutputRegionIterator> outIterVec;

        itk::ZeroFluxNeumannBoundaryCondition<InputImageType> in_nbc;
        //itk::ZeroFluxNeumannBoundaryCondition<OutputImageType> out_nbc;
        typedef typename itk::NeighborhoodAlgorithm::ImageBoundaryFacesCalculator<InputImageType>::FaceListType FaceListType;
        typedef typename FaceListType::iterator FaceListIteratorType;
        itk::NeighborhoodAlgorithm::ImageBoundaryFacesCalculator<InputImageType> bC;
        FaceListType faceList = bC(inImg, outputRegionForThread, m_KernelRadius);
        FaceListIteratorType fit;

        for (int in=0; in < numInputs; ++in)
        {
            inImgVec.push_back(const_cast<InputImageType*>(this->GetInput(in)));
            //inIterVec.push_back(InputNeighborhoodIterator());
        }
        for (int out=0; out < numOutputs; ++out)
        {
            outImgVec.push_back(const_cast<OutputImageType*>(this->GetOutput(out)));
            //outIterVec.push_back(OutputNeighborhoodIterator());
            //outIterVec.push_back(OutputRegionIterator());
        }

        // center pixel index (1D)
        const int cpid = m_NumNeighbourPixel / 2;

        // process boundary faces
        for (fit = faceList.begin(); fit != faceList.end() && !this->GetAbortGenerateData(); ++fit)
        {
            inIterVec.clear();
            for (int in=0; in < numInputs; ++in)
            {
                inIterVec.push_back(InputNeighborhoodIterator(m_KernelRadius, inImgVec[in], *fit));
                inIterVec[in].OverrideBoundaryCondition(&in_nbc);
                inIterVec[in].GoToBegin();
            }
            outIterVec.clear();
            for (int out=0; out < numOutputs; ++out)
            {
                //outIterVec[out] = OutputNeighborhoodIterator(m_KernelRadius, outImgVec[out], *fit);
                //outIterVec[out].OverrideBoundaryCondition(&out_nbc);
                //outIterVec[out] = OutputRegionIterator(outImgVec[out], *fit);
                outIterVec.push_back(OutputRegionIterator(outImgVec[out], *fit));
                outIterVec[out].GoToBegin();
            }

            while (!(outIterVec[0].IsAtEnd()) && !this->GetAbortGenerateData())
            {
                for (int in=0; in < numInputs; ++in)
                {
                    in_nhCont[in] = inIterVec[in].GetNeighborhood();
                    in_nhbufCont[in] = static_cast<InputImagePixelType*>(& in_nhCont[in].GetBufferReference()[0]);
                }
                //for (int out=0; out < numOutputs; ++out)
                //{
                //    out_nhCont[out] = outIterVec[out].GetNeighborhood();
                //    out_nhbufCont[out] = &out_nhCont[out].GetBufferReference()[0];

//              //      int x = outIterVec[out].GetIndex()[0];
//              //      int y = outIterVec[out].GetIndex()[1];
//              //      NMDebugAINoMPI(<< "pos: " << x << ", " << y << std::endl);
//              //      for (int k=0; k < 3; ++k)
//              //      {
//              //          for (int m=0; m < 3; ++m)
//              //          {
//              //              NMDebugAINoMPI(<< out_nhCont[out][k*3+m] << " ")
//              //          }
//              //          NMDebugAINoMPI(<< std::endl);
//              //      }
//              //      NMDebugAINoMPI(<< std::endl << std::endl);
                //}
                OutputIndexType outIdx = outIterVec[0].GetIndex();
                for (int d=0; d < TInputImage::ImageDimension; ++d)
                {
                    outPixIndex[d] = static_cast<int64_t>(outIdx[d]);
                }

                // call kernel callback function
                m_KernelFunc(TInputImage::ImageDimension, numInputs, numOutputs, m_NumNeighbourPixel,
                             m_AuxIntData.size(), m_AuxDoubleData.size(), m_AuxVarArLen,
                             m_LPRSize, m_LPRSpacing, outPixIndex.data(),
                             in_nhbufCont, outbuf, //out_nhbufCont,
                             m_AuxIntData.data(), m_AuxDoubleData.data(), m_vthAuxVarAr.at(threadId).data());


                for (int out=0; out < numOutputs; ++out)
                {
                    //outIterVec[out].SetCenterPixel(out_nhbufCont[out][cpid]);
                    outIterVec[out].Set(outbuf[out]);
                    ++outIterVec[out];
                }

                for (int in=0; in < numInputs; ++in)
                {
                    ++inIterVec[in];
                }
                progress.CompletedPixel();
            }
        }
    }
    catch (std::exception& se)
    {
        delete[] outbuf;
        delete[] in_nhbufCont;
        delete[] in_nhCont;
        //delete[] outPixIndex;

        NMProcErr(<< se.what());
        itkExceptionMacro(<< se.what());
    }
    catch(...)
    {
        delete[] outbuf;
        delete[] in_nhbufCont;
        delete[] in_nhCont;
        //delete[] outPixIndex;

        NMProcErr(<< "Unknown error in PyBMIModel!");
        itkExceptionMacro(<< "Unknown error in PyBMIModel!");
    }

    delete[] outbuf;
    delete[] in_nhbufCont;
    delete[] in_nhCont;
    //delete[] outPixIndex;

    // keep track of which threads actually processed pixels (s. WriteAuxStats)
    if (threadId < m_vthNumPix.size())
    {
        m_vthNumPix[threadId] += numPixel;
    }
}


template <class TInputImage, class TOutputImage>
void
BMIModelFilter<TInputImage, TOutputImage>
::SetKernelRadius(std::vector<int> radius)
{
    //if (m_KernelShape != "NO_KERNEL")
    {
        if (radius.size() == TInputImage::ImageDimension)
        {
            for (int r=0; r < radius.size(); ++r)
            {
                m_KernelRadius[r] = radius[r];
            }
        }
        else
        {
            NMProcWarn(<< "The provided kernel radius does not have the same number of dimensions as the input image(s)!");
        }
    }
}

template <class TInputImage, class TOutputImage>
void
BMIModelFilter<TInputImage, TOutputImage>
::ResetPipeline(void)
{
    m_PixCount = 0;
    m_NumNeighbourPixel = 0;
    m_BMIModule = nullptr;
    m_KernelFunc = nullptr;
    m_AuxDoubleData.clear();
    m_AuxDoubleDataSize = 0;
    m_AuxIntData.clear();
    m_AuxIntDataSize = 0;

    m_vthAuxVarAr.clear();
    m_vthNumPix.clear();
    m_KernelNumThreads = 1;
}

template <class TInputImage, class TOutputImage>
ITK_THREAD_RETURN_TYPE
BMIModelFilter<TInputImage, TOutputImage>
::ThreaderCallback( void *arg )
{
    ThreadStruct *str;
    itk::ThreadIdType  total, threadId, threadCount;

    threadId = ( (itk::MultiThreader::ThreadInfoStruct *)( arg ) )->ThreadID;
    threadCount = ( (itk::MultiThreader::ThreadInfoStruct *)( arg ) )->NumberOfThreads;

    str = (ThreadStruct *)( ( (itk::MultiThreader::ThreadInfoStruct *)( arg ) )->UserData );

    // execute the actual method with appropriate output region
    // first find out how many pieces extent can be split into.
    typename TOutputImage::RegionType splitRegion;
    total = str->Filter->SplitRequestedRegion(threadId, threadCount,
                                              splitRegion);

    if ( threadId < total )
    {
        str->Filter->ThreadedGenerateData(splitRegion, threadId);
    }

    return ITK_THREAD_RETURN_VALUE;
}

template <class TInputImage, class TOutputImage>
void BMIModelFilter<TInputImage, TOutputImage>
::BeforeThreadedGenerateData(void)
{
    // get a pointer to the user-defined array ('auxVarAr') storing persistent
    // ('global') auxilliary variables whose values are summarised for the
    // whole image (i.e. not just a kernel or image chunk). The summary values
    // vor those variables will be their max, min, mean, and standard deviation
    // statistics across kernels and processing regions
    if (m_BMIModule == nullptr)
    {
        return;
    }

    // run the user's init function before anything is read from the
    // BMI object, so that the kernel gets to see what it has set up
    // (i.e. the values of 'auxVarAr' are copied for each thread below)
    if (m_PixCount == 0)
    {
        // tell the BMI object how many (ITK) threads run the kernel function,
        // e.g. to split thresholds or counts into per-thread shares
        m_KernelNumThreads = (m_KernelFunc != nullptr && m_IsThreadable)
                             ? static_cast<int>(this->GetNumberOfThreads())
                             : 1;
        try
        {
            py::dict pysettings = m_BMIModule->mPyObject.attr("settings");
            pysettings["kernel_num_threads"] = py::int_(m_KernelNumThreads);
        }
        catch (py::error_already_set& eas)
        {
            itkExceptionMacro(<< "Failed setting 'kernel_num_threads': " << eas.what());
        }

        this->RunInitFunc();
    }

    std::string pyListErrMsg =
            "Please provide 'auxVarNames' as Python List (e.g. settings['auxVarNames'] = ['var1', 'var2'])";

    // establish admin data structures
    m_AuxVarArLen = 0;
    double_t* auxVar = nullptr; // = static_cast<double_t*>(m_BMIModule->d(m_AuxVarAr_Name));
    py::array_t<double> auxVarArPy = m_BMIModule->mPyObject.attr("values").attr("get")(py::cast(m_AuxVarAr_Name));

    if (    !auxVarArPy.is_none()
         && auxVarArPy.ptr() != nullptr
       )
    {
        py::buffer_info binfo = auxVarArPy.request();
        if (binfo.ndim > 0 && binfo.size > 0)
        {
            m_AuxVarArLen = binfo.size;
            auxVar = static_cast<double_t*>(binfo.ptr);
        }
    }

    const int numThreads = this->GetNumberOfThreads();
    py::dict settings = this->m_BMIModule->mPyObject.attr("settings");
    if (    settings.is_none()
         || settings.ptr() == nullptr
       )
    {
        itkExceptionMacro(<< pyListErrMsg);
    }

    m_AuxVarNames.clear();
    for (auto item : settings)
    {
        std::string key = item.first.cast<std::string>();
        if (key.compare(m_AuxVarNames_Name) == 0)
        {
            if (py::isinstance<py::list>(item.second))
            {
                for (auto name : item.second)
                {
                    if (py::isinstance<py::str>(name))
                    {
                        m_AuxVarNames.push_back(name.cast<std::string>());
                    }
                }
            }
            else if (py::isinstance<py::array>(item.second))
            {
                itkExceptionMacro(<< pyListErrMsg);
            }
            else if (py::isinstance<py::tuple>(item.second))
            {
                itkExceptionMacro(<< pyListErrMsg);
            }
            else if (py::isinstance<py::buffer>(item.second))
            {
                itkExceptionMacro(<< pyListErrMsg);
            }
        }
    }

    // per-thread copies of 'auxVarAr' (as set up by the AuxVars section of the
    // component's yaml configuration and/or the <BMIClass>_init hook); they
    // persist across stream regions and are summarised in AfterThreadedGenerateData
    if (m_PixCount == 0)
    {
        m_vthAuxVarAr.clear();
        for (int t=0; t < numThreads; ++t)
        {
            m_vthAuxVarAr.push_back(std::vector<double_t>(auxVar, auxVar + m_AuxVarArLen));
        }
        m_vthNumPix.assign(numThreads, 0);
    }
}

template <class TInputImage, class TOutputImage>
void BMIModelFilter<TInputImage, TOutputImage>
::RunPyHook(const std::string& funcName)
{
    // Hooks are optional. We look for
    //   1. a method '<funcName>(self)' on the BMI object, or, if there's none,
    //   2. a module-level function '<funcName>(bmi)', which gets the BMI object
    //      passed as its only argument (kept for backward compatibility)
    if (funcName.empty() || m_BMIModule == nullptr)
    {
        return;
    }
    std::string errMsg;
    try
    {
        py::object& bmiObj = m_BMIModule->mPyObject;
        if (bmiObj.ptr() == nullptr || bmiObj.is_none())
        {
            errMsg = "Python BMI object '" + m_BMIModule->mBMIClass + "' is not available!";
        }
        else
        {
            py::object hookFunc;
            bool bIsMethod = false;
            if (py::hasattr(bmiObj, funcName.c_str()))
            {
                hookFunc = bmiObj.attr(funcName.c_str());
                bIsMethod = true;
            }
            else
            {
                py::module_ module = py::module_::import(m_BMIModule->mPyModuleName.c_str());
                if (!py::hasattr(module, funcName.c_str()))
                {
                    return;
                }
                hookFunc = module.attr(funcName.c_str());
            }

            if (!PyCallable_Check(hookFunc.ptr()))
            {
                errMsg = "'" + funcName + "' is not callable!";
            }
            else
            {
                NMProcDebug(<< "Calling '" << funcName << "' ("
                            << (bIsMethod ? "method" : "module function") << ") ...");
                ::PyStdErrOutStreamRedirect redir{};
                if (bIsMethod)
                {
                    hookFunc();
                }
                else
                {
                    hookFunc(bmiObj);
                }
                m_BMIModule->logPyOutput(redir.stdoutString());
            }
        }
    }
    catch (py::error_already_set& eas)
    {
        errMsg = funcName + ": " + eas.what();
    }
    catch (std::exception& se)
    {
        errMsg = funcName + ": " + se.what();
    }

    if (!errMsg.empty())
    {
        NMProcErr(<< errMsg);
        itkExceptionMacro(<< errMsg);
    }
}

template <class TInputImage, class TOutputImage>
void BMIModelFilter<TInputImage, TOutputImage>
::RunInitFunc(void)
{
    this->RunPyHook(m_InitFuncName);
}

template <class TInputImage, class TOutputImage>
void BMIModelFilter<TInputImage, TOutputImage>
::RunFinalizeFunc(void)
{
    this->RunPyHook(m_FinalizeFuncName);
}

template <class TInputImage, class TOutputImage>
void BMIModelFilter<TInputImage, TOutputImage>
::ThreadedGenerateData(const OutputImageRegionType & outputRegionForThread,
                          itk::ThreadIdType threadId)
{
    this->RunKernelFunc(outputRegionForThread, threadId);
}


template <class TInputImage, class TOutputImage>
void BMIModelFilter<TInputImage, TOutputImage>
::AfterThreadedGenerateData(void)
{
    // nothing to do until the whole image has been processed
    if (m_PixCount < m_NumLPRPixels)
    {
        return;
    }

    try
    {
        this->WriteAuxStats();
        this->RunFinalizeFunc();
    }
    catch (itk::ExceptionObject&)
    {
        ResetPipeline();
        throw;
    }

    // make sure everything is set back to square one!
    ResetPipeline();
}

template <class TInputImage, class TOutputImage>
void BMIModelFilter<TInputImage, TOutputImage>
::WriteAuxStats(void)
{
    const size_t nvars = std::min(m_AuxVarNames.size(), static_cast<size_t>(m_AuxVarArLen));
    if (nvars == 0 || m_BMIModule == nullptr)
    {
        return;
    }

    // collect the final aux values of each 'thread'
    std::vector<std::vector<double_t> > finals;
    if (    m_KernelFunc != nullptr
         && m_NumNeighbourPixel > 0
       )
    {
        // kernel function: per-thread copies, but only of those
        // threads that actually processed any pixels
        for (size_t t=0; t < m_vthAuxVarAr.size() && t < m_vthNumPix.size(); ++t)
        {
            if (m_vthNumPix[t] > 0)
            {
                finals.push_back(m_vthAuxVarAr[t]);
            }
        }
    }
    else
    {
        // update(): works on auxVarAr directly, i.e. counts as a single thread
        double_t* auxVar = static_cast<double_t*>(m_BMIModule->GetValuePtr(m_AuxVarAr_Name));
        if (auxVar != nullptr)
        {
            finals.push_back(std::vector<double_t>(auxVar, auxVar + m_AuxVarArLen));
        }
    }

    if (finals.empty())
    {
        NMProcWarn(<< "No aux variable values to summarise!");
        return;
    }

    // summary statistics across threads
    const double_t n = static_cast<double_t>(finals.size());
    std::vector<double_t> vmin(nvars, itk::NumericTraits<double_t>::max());
    std::vector<double_t> vmax(nvars, itk::NumericTraits<double_t>::NonpositiveMin());
    std::vector<double_t> vsum(nvars, 0.0);
    // (shifted) sums for the (population) stddev; shifting by the
    // first value avoids cancellation errors (e.g. constant values -> 0)
    const std::vector<double_t>& vshift = finals[0];
    std::vector<double_t> vsumd(nvars, 0.0);
    std::vector<double_t> vsumd2(nvars, 0.0);
    for (const auto& fv : finals)
    {
        for (size_t l=0; l < nvars; ++l)
        {
            vmin[l] = std::min(vmin[l], fv[l]);
            vmax[l] = std::max(vmax[l], fv[l]);
            vsum[l] += fv[l];
            const double_t d = fv[l] - vshift[l];
            vsumd[l] += d;
            vsumd2[l] += d * d;
        }
    }
    std::vector<double_t> vmean(nvars), vsd(nvars);
    for (size_t l=0; l < nvars; ++l)
    {
        vmean[l] = vsum[l] / n;
        vsd[l] = ::sqrt(std::max(0.0, (vsumd2[l] - vsumd[l] * vsumd[l] / n) / n));
    }

    const std::vector<std::string> statNames = {"min", "max", "mean", "sum", "stddev"};
    const std::vector<std::vector<double_t>* > stats = {&vmin, &vmax, &vmean, &vsum, &vsd};

    // ----------------------------------------------------
    // write the aux table: one row per statistic, the first
    // (text) column 'statistic' identifies the row
    otb::SQLiteTable::Pointer auxTab;
    if (m_AuxVarDataIndex >= 0 && m_AuxVarDataIndex < this->GetNumberOfIndexedOutputs())
    {
        auxTab = dynamic_cast<otb::SQLiteTable*>(this->GetIndexedOutputs()[m_AuxVarDataIndex].GetPointer());
    }
    if (auxTab.IsNull() || auxTab->GetDbConnection() == nullptr)
    {
        NMProcWarn(<< "No aux table available - aux variable summary not written!");
        return;
    }

    auxTab->BeginTransaction();
    std::vector<std::string> colnames;
    std::vector<otb::AttributeTable::ColumnValue> colvalues;

    colnames.push_back("statistic");
    if (auxTab->ColumnExists(colnames[0]) < 0)
    {
        auxTab->AddColumn(colnames[0], otb::AttributeTable::ATTYPE_STRING);
    }
    otb::AttributeTable::ColumnValue sval;
    sval.type = otb::AttributeTable::ATTYPE_STRING;
    colvalues.push_back(sval);

    for (size_t l=0; l < nvars; ++l)
    {
        if (auxTab->ColumnExists(m_AuxVarNames[l]) < 0)
        {
            auxTab->AddColumn(m_AuxVarNames[l], otb::AttributeTable::ATTYPE_DOUBLE);
        }
        colnames.push_back(m_AuxVarNames[l]);
        otb::AttributeTable::ColumnValue cval;
        cval.type = otb::AttributeTable::ATTYPE_DOUBLE;
        colvalues.push_back(cval);
    }
    auxTab->EndTransaction();

    auxTab->PrepareBulkSet(colnames, true);
    for (size_t s=0; s < statNames.size(); ++s)
    {
        std::vector<char> sname(statNames[s].begin(), statNames[s].end());
        sname.push_back('\0');
        colvalues[0].tval = sname.data();
        for (size_t l=0; l < nvars; ++l)
        {
            colvalues[l+1].dval = (*stats[s])[l];
        }
        auxTab->DoBulkSet(colvalues);
    }

    NMProcDebug(<< "aux variable summary over " << finals.size() << " thread(s) written");
}

} // end of namspace
#endif // end of include guard
