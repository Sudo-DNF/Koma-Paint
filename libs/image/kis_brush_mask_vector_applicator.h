/*
 *  SPDX-FileCopyrightText: 2012 Sven Langkamp <sven.langkamp@gmail.com>
 *  SPDX-FileCopyrightText: 2012 Dmitry Kazakov <dimula73@gmail.com>
 *  SPDX-FileCopyrightText: 2022 L. E. Segovia <amy@amyspark.me>
 *
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#ifndef KIS_BRUSH_VECTOR_APPLICATOR_H
#define KIS_BRUSH_VECTOR_APPLICATOR_H

#include <xsimd_extensions/xsimd.hpp>

#if !defined(XSIMD_NO_SUPPORTED_ARCHITECTURE) && XSIMD_UNIVERSAL_BUILD_PASS

#include "kis_brush_mask_scalar_applicator.h"

#include <type_traits>
#include <vector>

class KisCircleMaskGenerator;

template<class V>
struct FastRowProcessor {
    FastRowProcessor(V *maskGenerator)
        : d(maskGenerator->d.data())
    {
    }

    template<typename _impl>
    void process(float *buffer, int width, float y, float cosa, float sina, float centerX, float centerY);

    typename V::Private *d;
};

template<class MaskGenerator, typename _impl>
struct KisBrushMaskVectorApplicator : public KisBrushMaskScalarApplicator<MaskGenerator, _impl> {
    KisBrushMaskVectorApplicator(MaskGenerator *maskGenerator)
        : KisBrushMaskScalarApplicator<MaskGenerator, _impl>(maskGenerator)
    {
    }

    void process(const QRect &rect) override
    {
        startProcessing(rect, TypeHelper<MaskGenerator, _impl>());
    }

protected:
    void processVector(const QRect &rect);
    void processVectorSupersampled(const QRect &rect);

    /**
     * Small antialiased dabs are supersampled, which the scalar path does
     * one sample at a time. Circles are supersampled with the vectorized
     * row processor instead: each sample is computed as valueAt() does
     * (in single rather than double precision) and averaged the same way.
     */
    static bool canVectorizeSupersampled(const MaskGenerator *maskGenerator)
    {
        return std::is_same<MaskGenerator, KisCircleMaskGenerator>::value
                && maskGenerator->shouldSupersample()
                && !maskGenerator->shouldSupersample6x6()
                && maskGenerator->spikes() == 2
                && !maskGenerator->isEmpty();
    }

private:
    template<class U, typename V>
    struct TypeHelper {
    };

private:
    template<class U>
    inline void startProcessing(const QRect &rect, TypeHelper<U, xsimd::generic>)
    {
        KisBrushMaskScalarApplicator<MaskGenerator, _impl>::processScalar(rect);
    }

    template<class U, typename V>
    inline void startProcessing(const QRect &rect, TypeHelper<U, V>)
    {
        MaskGenerator *m_maskGenerator = KisBrushMaskScalarApplicator<MaskGenerator, _impl>::m_maskGenerator;

        if (m_maskGenerator->shouldVectorize()) {
            processVector(rect);
        } else if (canVectorizeSupersampled(m_maskGenerator)) {
            processVectorSupersampled(rect);
        } else {
            KisBrushMaskScalarApplicator<MaskGenerator, _impl>::processScalar(rect);
        }
    }
};

template<class MaskGenerator, typename impl>
void KisBrushMaskVectorApplicator<MaskGenerator, impl>::processVector(const QRect &rect)
{
    using float_v = xsimd::batch<float, impl>;

    const MaskProcessingData *m_d = KisBrushMaskApplicatorBase::m_d;
    MaskGenerator *m_maskGenerator = KisBrushMaskScalarApplicator<MaskGenerator, impl>::m_maskGenerator;

    qreal random = 1.0;
    quint8 *dabPointer = m_d->device->data() + rect.y() * rect.width() * m_d->pixelSize;
    quint8 alphaValue = OPACITY_TRANSPARENT_U8;
    // this offset is needed when brush size is smaller then fixed device size
    int offset = (m_d->device->bounds().width() - rect.width()) * m_d->pixelSize;

    int width = rect.width();

    // We need to calculate with a multiple of the width of the simd register
    size_t alignOffset = 0;
    if (width % float_v::size != 0) {
        alignOffset = float_v::size - (width % float_v::size);
    }
    size_t simdWidth = width + alignOffset;

    auto *buffer =xsimd::vector_aligned_malloc<float>(simdWidth);

    FastRowProcessor<MaskGenerator> processor(m_maskGenerator);

    for (int y = rect.y(); y < rect.y() + rect.height(); y++) {
        processor.template process<impl>(buffer, simdWidth, y, m_d->cosa, m_d->sina, m_d->centerX, m_d->centerY);

        if (m_d->randomness != 0.0 || m_d->density != 1.0) {
            for (int x = 0; x < width; x++) {
                if (m_d->randomness != 0.0) {
                    random = (1.0 - m_d->randomness)
                        + m_d->randomness
                            * KisBrushMaskScalarApplicator<MaskGenerator, impl>::m_randomSource.generateNormalized();
                }

                alphaValue = quint8((OPACITY_OPAQUE_U8 - buffer[x] * 255) * random);

                // avoid computation of random numbers if density is full
                if (m_d->density != 1.0) {
                    // compute density only for visible pixels of the mask
                    if (alphaValue != OPACITY_TRANSPARENT_U8) {
                        if (!(m_d->density >= KisBrushMaskScalarApplicator<MaskGenerator, impl>::m_randomSource
                                                  .generateNormalized())) {
                            alphaValue = OPACITY_TRANSPARENT_U8;
                        }
                    }
                }

                if (m_d->color) {
                    memcpy(dabPointer, m_d->color, m_d->pixelSize);
                }

                m_d->colorSpace->applyAlphaU8Mask(dabPointer, &alphaValue, 1);
                dabPointer += m_d->pixelSize;
            }
        } else if (m_d->color) {
            m_d->colorSpace->fillInverseAlphaNormedFloatMaskWithColor(dabPointer, buffer, m_d->color, width);
            dabPointer += width * m_d->pixelSize;
        } else {
            m_d->colorSpace->applyInverseNormedFloatMask(dabPointer, buffer, width);
            dabPointer += width * m_d->pixelSize;
        } // endfor x
        dabPointer += offset;
    } // endfor y
    xsimd::vector_aligned_free(buffer);
}

template<class MaskGenerator, typename impl>
void KisBrushMaskVectorApplicator<MaskGenerator, impl>::processVectorSupersampled(const QRect &rect)
{
    using float_v = xsimd::batch<float, impl>;

    const MaskProcessingData *m_d = KisBrushMaskApplicatorBase::m_d;
    MaskGenerator *m_maskGenerator = KisBrushMaskScalarApplicator<MaskGenerator, impl>::m_maskGenerator;

    // The same sampling as KisBrushMaskScalarApplicator::processScalar()
    const int supersample = 3;
    const float invss = 1.0f / supersample;
    const int samplearea = supersample * supersample;

    qreal random = 1.0;
    quint8 *dabPointer = m_d->device->data() + rect.y() * rect.width() * m_d->pixelSize;
    // this offset is needed when brush size is smaller then fixed device size
    const int offset = (m_d->device->bounds().width() - rect.width()) * m_d->pixelSize;

    const int width = rect.width();
    size_t alignOffset = 0;
    if (width % float_v::size != 0) {
        alignOffset = float_v::size - (width % float_v::size);
    }
    const size_t simdWidth = width + alignOffset;

    float *buffer = xsimd::vector_aligned_malloc<float>(simdWidth);
    std::vector<int> values(width);
    std::vector<quint8> alphaValues(width);

    FastRowProcessor<MaskGenerator> processor(m_maskGenerator);

    for (int y = rect.y(); y < rect.y() + rect.height(); y++) {
        std::fill(values.begin(), values.end(), 0);
        for (int sy = 0; sy < supersample; sy++) {
            for (int sx = 0; sx < supersample; sx++) {
                // A sample at (x + sx/ss, y + sy/ss) is a sample at
                // (x, y + sy/ss) of a dab centered sx/ss further left.
                processor.template process<impl>(buffer, simdWidth, y + sy * invss,
                                                 m_d->cosa, m_d->sina,
                                                 m_d->centerX - sx * invss, m_d->centerY);
                for (int x = 0; x < width; x++) {
                    // valueAt() returns the mask value as a quint8
                    values[x] += quint8(255 * buffer[x]);
                }
            }
        }

        quint8 *rowPointer = dabPointer;
        for (int x = 0; x < width; x++) {
            const int value = values[x] / samplearea;

            if (m_d->randomness != 0.0) {
                random = (1.0 - m_d->randomness)
                    + m_d->randomness
                        * KisBrushMaskScalarApplicator<MaskGenerator, impl>::m_randomSource.generateNormalized();
            }

            quint8 alphaValue = quint8((OPACITY_OPAQUE_U8 - value) * random);

            // avoid computation of random numbers if density is full
            if (m_d->density != 1.0) {
                // compute density only for visible pixels of the mask
                if (alphaValue != OPACITY_TRANSPARENT_U8) {
                    if (!(m_d->density >= KisBrushMaskScalarApplicator<MaskGenerator, impl>::m_randomSource
                                              .generateNormalized())) {
                        alphaValue = OPACITY_TRANSPARENT_U8;
                    }
                }
            }

            if (m_d->color) {
                memcpy(dabPointer, m_d->color, static_cast<size_t>(m_d->pixelSize));
            }
            alphaValues[x] = alphaValue;
            dabPointer += m_d->pixelSize;
        }
        m_d->colorSpace->applyAlphaU8Mask(rowPointer, alphaValues.data(), width);
        dabPointer += offset;
    }
    xsimd::vector_aligned_free(buffer);
}

#endif /* !defined XSIMD_NO_SUPPORTED_ARCHITECTURE */

#endif /* KIS_BRUSH_VECTOR_APPLICATOR_H */
