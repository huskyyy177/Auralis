/* GstPEAQ
 * Copyright (C) 2006, 2007, 2010, 2011, 2012, 2013, 2014, 2015
 * Martin Holters <martin.holters@hsu-hh.de>
 *
 * gstpeaq.c: Compute objective audio quality measures
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Library General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Library General Public License for more details.
 *
 * You should have received a copy of the GNU Library General Public
 * License along with this library; if not, write to the
 * Free Software Foundation, Inc., 59 Temple Place - Suite 330,
 * Boston, MA 02111-1307, USA.
 */
/* Auralis, 2026-12-28. Ported numerical processing from gstpeaq.c
 * to a bounded stereo stream. See PORT.md for the changes. */
#include "auralis_peaq.h"
#include "port.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "fbearmodel.h"
#include "fftearmodel.h"
#include "leveladapter.h"
#include "modpatt.h"
#include "movaccum.h"
#include "movs.h"
#include "nn.h"
enum _MovAdvanced {
  MOVADV_RMS_MOD_DIFF,
  MOVADV_RMS_NOISE_LOUD_ASYM,
  MOVADV_SEGMENTAL_NMR,
  MOVADV_EHS,
  MOVADV_AVG_LIN_DIST,
  COUNT_MOV_ADVANCED
};

enum _MovBasic {
  MOVBASIC_BANDWIDTH_REF,
  MOVBASIC_BANDWIDTH_TEST,
  MOVBASIC_TOTAL_NMR,
  MOVBASIC_WIN_MOD_DIFF,
  MOVBASIC_ADB,
  MOVBASIC_EHS,
  MOVBASIC_AVG_MOD_DIFF_1,
  MOVBASIC_AVG_MOD_DIFF_2,
  MOVBASIC_RMS_NOISE_LOUD,
  MOVBASIC_MFPD,
  MOVBASIC_REL_DIST_FRAMES,
  COUNT_MOV_BASIC
};

typedef struct { float a[4096],b[4096]; unsigned used; } Input;
struct _GstPeaq {
  Input fft,fb;
  int final;
  gboolean advanced;
  gint channels;
  guint frame_counter;
  guint frame_counter_fb;
  guint loudness_reached_frame;
  PeaqEarModel *fft_ear_model;
  gpointer *ref_fft_ear_state;
  gpointer *test_fft_ear_state;
  PeaqEarModel *fb_ear_model;
  gpointer *ref_fb_ear_state;
  gpointer *test_fb_ear_state;
  PeaqLevelAdapter **level_adapter;
  PeaqModulationProcessor **ref_modulation_processor;
  PeaqModulationProcessor **test_modulation_processor;
  PeaqMovAccum *mov_accum[COUNT_MOV_BASIC];
  gdouble total_signal_energy;
  gdouble total_noise_energy;
};

static SRWLOCK lock=SRWLOCK_INIT;
static gboolean is_frame_above_threshold (gfloat *, guint, guint);
static void
free_per_channel_data (GstPeaq *peaq)
{
  guint c;

  if (peaq->ref_fft_ear_state) {
    for (c = 0; c < peaq->channels; c++)
      peaq_earmodel_state_free (peaq->fft_ear_model, peaq->ref_fft_ear_state[c]);
    g_free (peaq->ref_fft_ear_state);
  }
  if (peaq->test_fft_ear_state) {
    for (c = 0; c < peaq->channels; c++)
      peaq_earmodel_state_free (peaq->fft_ear_model, peaq->test_fft_ear_state[c]);
    g_free (peaq->test_fft_ear_state);
  }
  if (peaq->level_adapter) {
    for (c = 0; c < peaq->channels; c++)
      g_object_unref (peaq->level_adapter[c]);
    g_free (peaq->level_adapter);
  }
  if (peaq->ref_modulation_processor) {
    for (c = 0; c < peaq->channels; c++)
      g_object_unref (peaq->ref_modulation_processor[c]);
    g_free (peaq->ref_modulation_processor);
  }
  if (peaq->test_modulation_processor) {
    for (c = 0; c < peaq->channels; c++)
      g_object_unref (peaq->test_modulation_processor[c]);
    g_free (peaq->test_modulation_processor);
  }
  if (peaq->ref_fb_ear_state) {
    for (c = 0; c < peaq->channels; c++)
      peaq_earmodel_state_free (peaq->fb_ear_model, peaq->ref_fb_ear_state[c]);
    g_free (peaq->ref_fb_ear_state);
  }
  if (peaq->test_fb_ear_state) {
    for (c = 0; c < peaq->channels; c++)
      peaq_earmodel_state_free (peaq->fb_ear_model, peaq->test_fb_ear_state[c]);
    g_free (peaq->test_fb_ear_state);
  }
}

static void
alloc_per_channel_data (GstPeaq *peaq)
{
  guint c;

  peaq->ref_fft_ear_state = g_new (gpointer, peaq->channels);
  peaq->test_fft_ear_state = g_new (gpointer, peaq->channels);
  peaq->level_adapter = g_new (PeaqLevelAdapter *, peaq->channels);
  peaq->ref_modulation_processor = g_new (PeaqModulationProcessor *, peaq->channels);
  peaq->test_modulation_processor = g_new (PeaqModulationProcessor *, peaq->channels);
  for (c = 0; c < peaq->channels; c++) {
    peaq->ref_fft_ear_state[c] = peaq_earmodel_state_alloc (peaq->fft_ear_model);
    peaq->test_fft_ear_state[c] = peaq_earmodel_state_alloc (peaq->fft_ear_model);
    peaq->level_adapter[c] = peaq_leveladapter_new (peaq->fft_ear_model);
    peaq->ref_modulation_processor[c] =
      peaq_modulationprocessor_new (peaq->fft_ear_model);
    peaq->test_modulation_processor[c] =
      peaq_modulationprocessor_new (peaq->fft_ear_model);
  }
  if (peaq->advanced) {
    peaq->ref_fb_ear_state = g_new (gpointer, peaq->channels);
    peaq->test_fb_ear_state = g_new (gpointer, peaq->channels);
    for (c = 0; c < peaq->channels; c++) {
      peaq->ref_fb_ear_state[c] = peaq_earmodel_state_alloc (peaq->fb_ear_model);
      peaq->test_fb_ear_state[c] = peaq_earmodel_state_alloc (peaq->fb_ear_model);
      peaq_leveladapter_set_ear_model (peaq->level_adapter[c], peaq->fb_ear_model);
      peaq_modulationprocessor_set_ear_model (peaq->ref_modulation_processor[c],
                                              peaq->fb_ear_model);
      peaq_modulationprocessor_set_ear_model (peaq->test_modulation_processor[c],
                                              peaq->fb_ear_model);
    }
  }
}
static void
apply_ear_model (PeaqEarModel *model, guint channels, gfloat *data,
                 gpointer *state)
{
  guint c;
  guint frame_size = peaq_earmodel_get_frame_size (model);
  for (c = 0; c < channels; c++) {
    gfloat *data_c;
    if (channels != 1) {
      guint i;
      data_c = g_newa (gfloat, frame_size);
      for (i = 0; i < frame_size; i++) {
        data_c[i] = data[channels * i +c];
      }
    } else {
      data_c = data;
    }
    peaq_earmodel_process_block (model, state[c], data_c);
  }
}

static void
apply_ear_model_and_preprocess (GstPeaq *peaq, PeaqEarModel *model,
                                gfloat *refdata, gfloat *testdata,
                                gpointer *refstate, gpointer *teststate,
                                guint frame_counter)
{
  guint c;
  gint channels = peaq->channels;
  apply_ear_model (model, channels, refdata, refstate);
  apply_ear_model (model, channels, testdata, teststate);
  for (c = 0; c < channels; c++) {
    gdouble const *ref_excitation =
      peaq_earmodel_get_excitation (model, refstate[c]);
    gdouble const *test_excitation =
      peaq_earmodel_get_excitation (model, teststate[c]);
    gdouble const *ref_unsmeared_excitation =
      peaq_earmodel_get_unsmeared_excitation (model, refstate[c]);
    gdouble const *test_unsmeared_excitation =
      peaq_earmodel_get_unsmeared_excitation (model, teststate[c]);

    peaq_leveladapter_process (peaq->level_adapter[c],
                               ref_excitation, test_excitation);
    peaq_modulationprocessor_process (peaq->ref_modulation_processor[c],
                                      ref_unsmeared_excitation);
    peaq_modulationprocessor_process (peaq->test_modulation_processor[c],
                                      test_unsmeared_excitation);

    if (peaq->loudness_reached_frame == G_MAXUINT) {
      if (peaq_earmodel_calc_loudness (model, refstate[c]) > 0.1 &&
          peaq_earmodel_calc_loudness (model, teststate[c]) > 0.1)
        peaq->loudness_reached_frame = frame_counter;
    }
  }
}

static void
process_fft_block_basic (GstPeaq *peaq, gfloat *refdata, gfloat *testdata)
{
  guint i;
  gint channels = peaq->channels;

  PeaqEarModel *ear_params = peaq->fft_ear_model;
  guint frame_size = peaq_earmodel_get_frame_size (ear_params);

  gboolean above_thres =
    is_frame_above_threshold (refdata, frame_size, channels);

  for (i = 0; i < COUNT_MOV_BASIC; i++)
    peaq_movaccum_set_tentative (peaq->mov_accum[i], !above_thres);

  apply_ear_model_and_preprocess (peaq, peaq->fft_ear_model,
                                  refdata, testdata,
                                  peaq->ref_fft_ear_state,
                                  peaq->test_fft_ear_state,
                                  peaq->frame_counter);


  if (peaq->frame_counter >= 24) {
    peaq_mov_modulation_difference (peaq->ref_modulation_processor,
                                    peaq->test_modulation_processor,
                                    peaq->mov_accum[MOVBASIC_AVG_MOD_DIFF_1],
                                    peaq->mov_accum[MOVBASIC_AVG_MOD_DIFF_2],
                                    peaq->mov_accum[MOVBASIC_WIN_MOD_DIFF]);
  }


  if (peaq->frame_counter >= 24 &&
      peaq->frame_counter - 3 >= peaq->loudness_reached_frame) {
    peaq_mov_noise_loudness (peaq->ref_modulation_processor,
                             peaq->test_modulation_processor,
                             peaq->level_adapter,
                             peaq->mov_accum[MOVBASIC_RMS_NOISE_LOUD]);
  }


  peaq_mov_bandwidth (peaq->ref_fft_ear_state,
                      peaq->test_fft_ear_state,
                      peaq->mov_accum[MOVBASIC_BANDWIDTH_REF],
                      peaq->mov_accum[MOVBASIC_BANDWIDTH_TEST]);


  peaq_mov_nmr (PEAQ_FFTEARMODEL (peaq->fft_ear_model),
                peaq->ref_fft_ear_state,
                peaq->test_fft_ear_state,
                peaq->mov_accum[MOVBASIC_TOTAL_NMR],
                peaq->mov_accum[MOVBASIC_REL_DIST_FRAMES]);


  peaq_mov_prob_detect(peaq->fft_ear_model,
                       peaq->ref_fft_ear_state,
                       peaq->test_fft_ear_state,
                       peaq->channels,
                       peaq->mov_accum[MOVBASIC_ADB],
                       peaq->mov_accum[MOVBASIC_MFPD]);


  peaq_mov_ehs (peaq->fft_ear_model, peaq->ref_fft_ear_state,
                peaq->test_fft_ear_state, peaq->mov_accum[MOVBASIC_EHS]);

  for (i = 0; i < channels * frame_size / 2; i++) {
    peaq->total_signal_energy
      += refdata[i] * refdata[i];
    peaq->total_noise_energy
      += (refdata[i] - testdata[i]) * (refdata[i] - testdata[i]);
  }

  peaq->frame_counter++;
}

static void
process_fft_block_advanced (GstPeaq *peaq, gfloat *refdata, gfloat *testdata)
{
  guint i;
  gint channels = peaq->channels;

  PeaqEarModel *ear_params = peaq->fft_ear_model;
  guint frame_size = peaq_earmodel_get_frame_size (ear_params);

  gboolean above_thres =
    is_frame_above_threshold (refdata, frame_size, channels);

  peaq_movaccum_set_tentative (peaq->mov_accum[MOVADV_SEGMENTAL_NMR],
                               !above_thres);
  peaq_movaccum_set_tentative (peaq->mov_accum[MOVADV_EHS], !above_thres);

  apply_ear_model (peaq->fft_ear_model, channels, refdata,
                   peaq->ref_fft_ear_state);
  apply_ear_model (peaq->fft_ear_model, channels, testdata,
                   peaq->test_fft_ear_state);


  peaq_mov_nmr (PEAQ_FFTEARMODEL (peaq->fft_ear_model),
                peaq->ref_fft_ear_state,
                peaq->test_fft_ear_state,
                peaq->mov_accum[MOVADV_SEGMENTAL_NMR],
                NULL);


  peaq_mov_ehs (peaq->fft_ear_model, peaq->ref_fft_ear_state,
                peaq->test_fft_ear_state, peaq->mov_accum[MOVADV_EHS]);

  for (i = 0; i < channels * frame_size / 2; i++) {
    peaq->total_signal_energy += refdata[i] * refdata[i];
    peaq->total_noise_energy
      += (refdata[i] - testdata[i]) * (refdata[i] - testdata[i]);
  }

  peaq->frame_counter++;
}

static void
process_fb_block (GstPeaq *peaq, gfloat *refdata, gfloat *testdata)
{
  gint channels = peaq->channels;
  PeaqEarModel *ear_params = peaq->fb_ear_model;
  guint frame_size = peaq_earmodel_get_frame_size (ear_params);

  gboolean above_thres =
    is_frame_above_threshold (refdata, frame_size, channels);

  peaq_movaccum_set_tentative (peaq->mov_accum[MOVADV_RMS_MOD_DIFF],
                               !above_thres);
  peaq_movaccum_set_tentative (peaq->mov_accum[MOVADV_RMS_NOISE_LOUD_ASYM],
                               !above_thres);
  peaq_movaccum_set_tentative (peaq->mov_accum[MOVADV_AVG_LIN_DIST],
                               !above_thres);

  apply_ear_model_and_preprocess (peaq, peaq->fb_ear_model,
                                  refdata, testdata,
                                  peaq->ref_fb_ear_state,
                                  peaq->test_fb_ear_state,
                                  peaq->frame_counter_fb);


  if (peaq->frame_counter_fb >= 125) {
    peaq_mov_modulation_difference (peaq->ref_modulation_processor,
                                    peaq->test_modulation_processor,
                                    peaq->mov_accum[MOVADV_RMS_MOD_DIFF],
                                    NULL, NULL);
  }


  if (peaq->frame_counter_fb >= 125 &&
      peaq->frame_counter_fb - 13 >= peaq->loudness_reached_frame) {
    peaq_mov_noise_loud_asym (peaq->ref_modulation_processor,
                              peaq->test_modulation_processor,
                              peaq->level_adapter,
                              peaq->mov_accum[MOVADV_RMS_NOISE_LOUD_ASYM]);
    peaq_mov_lin_dist (peaq->ref_modulation_processor,
                       peaq->test_modulation_processor,
                       peaq->level_adapter,
                       peaq->ref_fb_ear_state,
                       peaq->mov_accum[MOVADV_AVG_LIN_DIST]);
  }

  peaq->frame_counter_fb++;
}
static gboolean
is_frame_above_threshold (gfloat *framedata, guint framesize, guint channels)
{
  gfloat sum;
  guint i, c;

  for (c = 0; c < channels; c++) {
    sum = 0;
    for (i = 0; i < 5; i++)
      sum += fabs (framedata[channels * i + c]);
    while (i < framesize) {
      sum += fabs (framedata[channels * i + c]) -
        fabs (framedata[channels * (i - 5) + c]);
      if (sum >= 200. / 32768)
        return TRUE;
      i++;
    }
  }
  return FALSE;
}


GstPeaq *auralis_peaq_create(int advanced,double spl) {
    if(!isfinite(spl) || spl<0 || spl>130)return NULL;
    AcquireSRWLockExclusive(&lock);
    GstPeaq *peaq=g_new0(GstPeaq,1);
    peaq->channels=2;
    peaq->advanced=!!advanced;
    peaq->loudness_reached_frame=G_MAXUINT;
    peaq->fft_ear_model=g_object_new(PEAQ_TYPE_FFTEARMODEL,NULL);
    g_object_set(peaq->fft_ear_model,"playback-level",spl,NULL);
    if(advanced) {
        peaq->fb_ear_model=g_object_new(PEAQ_TYPE_FILTERBANKEARMODEL,NULL);
        g_object_set(peaq->fb_ear_model,"playback-level",spl,NULL);
        g_object_set(peaq->fft_ear_model,"number-of-bands",55u,NULL);
    }
    for(guint i=0;i<COUNT_MOV_BASIC;++i)peaq->mov_accum[i]=peaq_movaccum_new();
        if (peaq->advanced) {
          peaq_movaccum_set_mode (peaq->mov_accum[MOVADV_RMS_MOD_DIFF],
                                  MODE_RMS);
          peaq_movaccum_set_mode (peaq->mov_accum[MOVADV_SEGMENTAL_NMR],
                                  MODE_AVG);
          peaq_movaccum_set_mode (peaq->mov_accum[MOVADV_EHS], MODE_AVG);
          peaq_movaccum_set_mode (peaq->mov_accum[MOVADV_AVG_LIN_DIST],
                                  MODE_AVG);
          peaq_movaccum_set_mode (peaq->mov_accum[MOVADV_RMS_NOISE_LOUD_ASYM],
                                  MODE_RMS_ASYM);
        } else {
          peaq_movaccum_set_mode (peaq->mov_accum[MOVBASIC_BANDWIDTH_REF],
                                  MODE_AVG);
          peaq_movaccum_set_mode (peaq->mov_accum[MOVBASIC_BANDWIDTH_TEST],
                                  MODE_AVG);
          peaq_movaccum_set_mode (peaq->mov_accum[MOVBASIC_TOTAL_NMR],
                                  MODE_AVG_LOG);
          peaq_movaccum_set_mode (peaq->mov_accum[MOVBASIC_WIN_MOD_DIFF],
                                  MODE_AVG_WINDOW);
          peaq_movaccum_set_mode (peaq->mov_accum[MOVBASIC_ADB], MODE_ADB);
          peaq_movaccum_set_mode (peaq->mov_accum[MOVBASIC_EHS], MODE_AVG);
          peaq_movaccum_set_mode (peaq->mov_accum[MOVBASIC_AVG_MOD_DIFF_1],
                                  MODE_AVG);
          peaq_movaccum_set_mode (peaq->mov_accum[MOVBASIC_AVG_MOD_DIFF_2],
                                  MODE_AVG);
          peaq_movaccum_set_mode (peaq->mov_accum[MOVBASIC_RMS_NOISE_LOUD],
                                  MODE_RMS);
          peaq_movaccum_set_mode (peaq->mov_accum[MOVBASIC_MFPD],
                                  MODE_FILTERED_MAX);
          peaq_movaccum_set_mode (peaq->mov_accum[MOVBASIC_REL_DIST_FRAMES],
                                  MODE_AVG);
        }

    for(guint i=0;i<COUNT_MOV_BASIC;++i)
        peaq_movaccum_set_channels(peaq->mov_accum[i],!advanced && (i==MOVBASIC_ADB || i==MOVBASIC_MFPD)?1:2);
    alloc_per_channel_data(peaq);
    ReleaseSRWLockExclusive(&lock);
    return peaq;
}
void auralis_peaq_destroy(GstPeaq *peaq) {
    if(!peaq)return;
    AcquireSRWLockExclusive(&lock);
    free_per_channel_data(peaq);
    g_object_unref(peaq->fft_ear_model);
    g_object_unref(peaq->fb_ear_model);
    for(guint i=0;i<COUNT_MOV_BASIC;++i)g_object_unref(peaq->mov_accum[i]);
    g_free(peaq);
    ReleaseSRWLockExclusive(&lock);
}

typedef void (*Process)(GstPeaq*,float*,float*);
static void feed(GstPeaq *peaq,Input *in,PeaqEarModel *model,Process run,const float *a,const float *b,unsigned n) {
    const unsigned size=peaq_earmodel_get_frame_size(model);
    const unsigned step=peaq_earmodel_get_step_size(model);
    assert(size<=2048 && step<=size && step>0);
    if(!n && in->used) {
        memset(in->a+2*in->used,0,(size-in->used)*2*sizeof(float));
        memset(in->b+2*in->used,0,(size-in->used)*2*sizeof(float));
        run(peaq,in->a,in->b);
        in->used=0;
        return;
    }
    while(n) {
        unsigned count=MIN(n,size-in->used);
        memcpy(in->a+2*in->used,a,2*count*sizeof(float));
        memcpy(in->b+2*in->used,b,2*count*sizeof(float));
        in->used+=count;
        n-=count;a+=count*2;b+=count*2;
        if(in->used!=size)continue;
        run(peaq,in->a,in->b);
        in->used-=step;
        memmove(in->a,in->a+2*step,in->used*2*sizeof(float));
        memmove(in->b,in->b+2*step,in->used*2*sizeof(float));
    }
}
static void blocks(GstPeaq *peaq,const float *a,const float *b,unsigned n) {
    feed(peaq,&peaq->fft,peaq->fft_ear_model,peaq->advanced?process_fft_block_advanced:process_fft_block_basic,a,b,n);
    if(peaq->advanced)feed(peaq,&peaq->fb,peaq->fb_ear_model,process_fb_block,a,b,n);
}
void auralis_peaq_add(GstPeaq *peaq,const float *a,const float *b,unsigned frames) {
    if(!peaq || !frames || !a || !b || peaq->final)return;
    AcquireSRWLockExclusive(&lock);
    blocks(peaq,a,b,frames);
    ReleaseSRWLockExclusive(&lock);
}
int auralis_peaq_finish(GstPeaq *peaq,AuralisPeaqOutput *r) {
    if(!peaq || !r || peaq->final)return 0;
    AcquireSRWLockExclusive(&lock);
    peaq->final=1;
    blocks(peaq,NULL,NULL,0);
    memset(r,0,sizeof *r);
    r->fft_frames=peaq->frame_counter;
    r->filter_frames=peaq->frame_counter_fb;
    r->count=peaq->advanced?COUNT_MOV_ADVANCED:COUNT_MOV_BASIC;
    int valid=1;
    for(int i=0;i<r->count;++i) {
        r->mov[i]=peaq_movaccum_get_value(peaq->mov_accum[i]);
        if(!isfinite(r->mov[i]))valid=0;
    }
    if(valid) {
        r->di=peaq->advanced?peaq_calculate_di_advanced(r->mov):peaq_calculate_di_basic(r->mov);
        r->odg=peaq_calculate_odg(r->di);
    }
    ReleaseSRWLockExclusive(&lock);
    return valid && isfinite(r->odg) && isfinite(r->di);
}
