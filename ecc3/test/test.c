
#define CNFGOGL
#define CNFG_IMPLEMENTATION
#include "../../colorchord2/rawdraw/rawdraw_sf.h"
#include "../../colorchord2/cnfa/CNFA_pulse.c"
#include "../../colorchord2/cnfa/CNFA.c"


#include <math.h>
#include <ctype.h>

#define ECC3_BPERO 24
#define ECC3_OCTAVES 7
#define ECC3_NUM_LIN_LEDS 60

#define ECC3_AUDIO_LEVEL(x) ((x)>>1)

#include "../embeddedcc3.h"

#define TARG_SPS 48000

//#define FREQ_BASE 41.2034 // E1
#define FREQ_BASE 32.7032 // C1


	// Radians.  Smaller numbers make NC sharper.  Larger, NC bigger.
	// 1.25 is selected specifically because it is the minimum to always
	// fully detect microtones.  Any smaller and there become unresolvable notes.
	// **cannot exceed 1.57**, because of integer overflow */
	// 1.05 may be fine with almost all microtones.
float setRot = 1.25;
float gTargetQ = 1.0;


#define NCSPECMAX 8192
float NCspectrogram[NCSPECMAX][ECC3_BINS];
int NCspechead;
void UpdateRot()
{

	ecc3_ncrotateC = cos(setRot)*((1ULL<<32)-1);
	ecc3_ncrotateS = sin(setRot)*((1ULL<<32)-1);
	printf( "Rotation: %f radians\n", setRot );



	for( int i = 0; i < ECC3_BINS; i++ )
	{
		float fTarget = FREQ_BASE * pow( 2, (i-0.5)/(float)ECC3_BPERO );
		float omegaPerSample = fTarget / TARG_SPS * 3.1415926 * 2;

		// Janky test that Vega wanted me to do to give base more
		// precision on the low end time-wise.
		//float Q = 0.1 + i*0.0046875; // Higher Q = more narrow.
		float Q = gTargetQ;

		float tFalloff = 1-(1./Q*omegaPerSample/ECC3_BPERO);

		float rescalePhasor = ((tFalloff+1)/2); // Is this right?  It looks right.
		ecc3_constants[i] = cos( omegaPerSample ) * ((1ULL<<32)-1) * rescalePhasor;
		ecc3_phasorsin[i] = sin( omegaPerSample ) * ((1ULL<<32)-1);
		ecc3_phasorcos[i] = cos( omegaPerSample ) * ((1ULL<<32)-1);
		ecc3_iirfalloff[i] = tFalloff *(1ULL<<32);

		// Treat ECC3_BINS = unity.
		float power_falloff = pow( 0.5, ((ECC3_BINS-i)/(float)ECC3_BPERO));
		ecc3_powerfalloff[i] = power_falloff*(1ULL<<32);

		printf( "%d: %f: om:%f %llu %llu\n", i, fTarget, omegaPerSample, (1ULL<<32)-ecc3_constants[i], (1ULL<<32)-ecc3_iirfalloff[i] );
	}

}

void HandleKey( int keycode, int bDown )
{
	if( !bDown ) return;
	switch( toupper( keycode ) )
	{
	case 'A': setRot += 0.1; break;
	case 'Q': setRot -= 0.1; break;
	case 'W': gTargetQ += 0.05; break;
	case 'S': gTargetQ -= 0.05; if( gTargetQ < 0.05 ) gTargetQ = 0.05; break;
	}
	UpdateRot();
}

void HandleButton( int x, int y, int button, int bDown )
{
	
}

void HandleMotion( int x, int y, int mask ) { }

int HandleDestroy() { return 0; }

embeddedcc3 cc3;

float maxv = 0;
float powers[ECC3_BINS];
float reals[ECC3_BINS];
float imags[ECC3_BINS];

void AudioCB( struct CNFADriver * sd, short * out, short * in, int framesp, int framesr )
{
	ECC3Update( &cc3, in, framesr );

//	printf( "%d\n", ecc3_constants[0] );
//	printf( "%d %d %d\n", framesr, cc3.spreva2[0], cc3.spreva2[1] );
		for( int i = 0; i < ECC3_BINS; i++ )
		{
			float fTarget = FREQ_BASE * pow( 2, (i-0.5)/(float)ECC3_BPERO );
			float omegaPerSample = fTarget / TARG_SPS * 3.1415926 * 2;

			float sprev = cc3.spreva2[i][0];
			float sprev2 = cc3.spreva2[i][1];
			float coeff = 2 * (ecc3_phasorcos[i] / (float)(1ULL<<32));

			float power = sprev*sprev + sprev2*sprev2 - (coeff * sprev * sprev2);


			float coeff_s = 2 * sin( omegaPerSample );
			double rR = 0.5 * coeff   * sprev - sprev2;
			double rI = 0.5 * coeff_s * sprev;
			//printf ("%f %f  %f %f (%f %f)\n", sprev, sprev2, rR, rI, coeff_s, coeff );
			reals[i] = rR;
			imags[i] = rI;

			power = sqrt( power );
			powers[i] = power;
			if( power > maxv ) maxv = power;
		}


	for( int i = 0; i < ECC3_BINS; i++ )
	{
		NCspectrogram[NCspechead%NCSPECMAX][i] = cc3.nc_values[i];
	}
	NCspechead++;

	ECC3ComputeNotes(&cc3);
	ECC3UpdateLinearLEDs(&cc3);
	//ECC3UpdateAllSameLEDs(&cc3);
}

int main()
{
	struct CNFADriver * cnfad = 0;
	CNFGSetup( "Embedded ColorChord 3 Test App", 1024, 768 );
	cnfad = CNFAInit( 0, "ecc3", AudioCB, 0, TARG_SPS, 0, 1, 256, 0, 0, 0 );

	ECC3Reset( &cc3 );

	UpdateRot();

	while(CNFGHandleInput())
	{
		CNFGBGColor = 0x000000ff;

		short w, h;
		CNFGClearFrame();
		CNFGGetDimensions( &w, &h );

		//Change color to white.
		CNFGColor( 0xffffffff ); 

		float fpv = (float)w / ECC3_BINS;
		float fx = 0;

		fx = 0;

		float BPERONCTotals[ECC3_BPERO] = { 0 };


		{
			uint32_t specgram[ECC3_BINS*2][w];
			for( int x = 0; x < w/2; x++ )
			{
				for( int i = 0; i < ECC3_BINS; i++ )
				{
					float v = NCspectrogram[(((NCspechead-x-1)%NCSPECMAX)+NCSPECMAX)%NCSPECMAX][i];
					float scale = 1;
					int vpos = i;
					if( v <= 0 )
					{
						specgram[(ECC3_BINS-i-1)*2+0][x*2+0] = 0x00000000;
						specgram[(ECC3_BINS-i-1)*2+1][x*2+0] = 0x00000000;
						specgram[(ECC3_BINS-i-1)*2+0][x*2+1] = 0x00000000;
						specgram[(ECC3_BINS-i-1)*2+1][x*2+1] = 0x00000000;
					}
					else
					{
						int vsc = v*scale;
						if( vsc > 255 ) vsc = 255;
						uint32_t hex = ECC3toHEX( (i%ECC3_BPERO)*8, 255, vsc );
						hex = ( ((hex&0xff)<<16) | ((hex&0xff00)<<16) | ((hex&0xff0000)>>8) | 0xff );
						specgram[(ECC3_BINS-i-1)*2+0][x*2+0] = hex;
						specgram[(ECC3_BINS-i-1)*2+1][x*2+0] = hex;
						specgram[(ECC3_BINS-i-1)*2+0][x*2+1] = hex;
						specgram[(ECC3_BINS-i-1)*2+1][x*2+1] = hex;
					}
				}
			}
			CNFGBlitImage( specgram, 16, 0, w, ECC3_BINS*2 );
		}



		for( int i = 0; i < ECC3_BINS-1; i++ )
		{
			//float v = powers[i];
			//const float scale = 0.0001;
			float inrP = reals[i];
			float iniP = imags[i];
			float inrN = reals[i+1];
			float iniN = imags[i+1];

			float relativeRotateP = 0;
			float relativeRotate = setRot;

			float rP = cos(relativeRotateP)*inrP - sin(relativeRotateP)*iniP;
			float iP = sin(relativeRotateP)*inrP + cos(relativeRotateP)*iniP;
			float rN = cos(relativeRotate)*inrN - sin(relativeRotate)*iniN;
			float iN = sin(relativeRotate)*inrN + cos(relativeRotate)*iniN;
			float v =  -(rP * rN + iP * iN);
			float ascale = ecc3_powerfalloff[i] / (float)(1ULL<<32);

			int negative = 0;
			if( v < 0 ) { v = -v; negative = 1; }


			v = sqrt(v);

			int noteinoctave = i%ECC3_BPERO;
			int o = i/ECC3_BPERO;
			float rpower = 1.0;
			if( o == 0 )
			{
				rpower = noteinoctave / (float)ECC3_BPERO;
			}
			else if( o == ECC3_OCTAVES-1 )
			{
				rpower = (ECC3_BPERO - noteinoctave - 1) / (float)ECC3_BPERO;
			}
			BPERONCTotals[noteinoctave] += v * rpower * (negative?0:1) * ascale;

			float scale = 0.01*ascale;
			if( negative )
			{
				uint32_t hex = ECC3toHEX( (i%ECC3_BPERO)*8, 255, 127 );
				CNFGColor( ((hex&0xff)<<16) | ((hex&0xff00)<<16) | ((hex&0xff0000)>>8) | 0xff );
				CNFGTackRectangle( fx, h*3/4, fx+fpv, h*3/4+v*scale ); 
			}
			else
			{
				uint32_t hex = ECC3toHEX( (i%ECC3_BPERO)*8, 255, 255 );
				CNFGColor( ((hex&0xff)<<16) | ((hex&0xff00)<<16) | ((hex&0xff0000)>>8) | 0xff );
				CNFGTackRectangle( fx, h*3/4-v*scale, fx+fpv, h*3/4 ); 
			}

				uint32_t hex = ECC3toHEX( (i%ECC3_BPERO)*8, 255, 255 );
				CNFGColor( ((hex&0xff)<<16) | ((hex&0xff00)<<16) | ((hex&0xff0000)>>8) | 0xff );

			float p = (rP * rP + iP * iP);
			CNFGTackRectangle( fx, h-(sqrt(p))*scale, fx+fpv, h ); 


			fx += fpv;
		}


		fx = 0;

		for( int i = 0; i < ECC3_BPERO; i++ )
		{
			float v =  BPERONCTotals[i];
			int negative = v < 0;

			float scale = 0.003;

			if( negative )
			{
				v *= -1;
				uint32_t hex = ECC3toHEX( (i%ECC3_BPERO)*8, 255, 127 );
				CNFGColor( ((hex&0xff)<<16) | ((hex&0xff00)<<16) | ((hex&0xff0000)>>8) | 0xff );
				CNFGTackRectangle( fx, h*2/4, fx+fpv, h*2/4+v*scale ); 
			}
			else
			{
				uint32_t hex = ECC3toHEX( (i%ECC3_BPERO)*8, 255, 255 );
				CNFGColor( ((hex&0xff)<<16) | ((hex&0xff00)<<16) | ((hex&0xff0000)>>8) | 0xff );
				CNFGTackRectangle( fx, h*2/4-v*scale, fx+fpv, h*2/4 ); 
			}


			fx += fpv;
		}


		fx = w/4;
		for( int i = 0; i < ECC3_BPERO; i++ )
		{
			float v = cc3.folded_dft_nc[i];
			int negative = v < 0;

			float scale = 0.1;
			if( negative )
			{
				v *= -1;
				uint32_t hex = ECC3toHEX( (i%ECC3_BPERO)*8, 255, 127 );
				CNFGColor( ((hex&0xff)<<16) | ((hex&0xff00)<<16) | ((hex&0xff0000)>>8) | 0xff );
				CNFGTackRectangle( fx, h*2/4, fx+fpv, h*2/4+v*scale ); 
			}
			else
			{
				uint32_t hex = ECC3toHEX( (i%ECC3_BPERO)*8, 255, 255 );
				CNFGColor( ((hex&0xff)<<16) | ((hex&0xff00)<<16) | ((hex&0xff0000)>>8) | 0xff );
				CNFGTackRectangle( fx, h*2/4-v*scale, fx+fpv, h*2/4 ); 
			}


			fx += fpv;
		}

		CNFGColor( 0xffffffff );
		CNFGPenX = 0;
		CNFGPenY = h-26;
		char cts[1024];
		sprintf( cts, "Rot: %.2f\nQ: %.2f\n", setRot, gTargetQ );
		CNFGDrawText( cts, 2 );

		int dx = w / ECC3_NUM_LIN_LEDS;
		int px = 0;
		for( int i = 0 ; i < ECC3_NUM_LIN_LEDS; i++ )
		{
			CNFGColor( 0xffffffff );
			CNFGBGColor = ( (cc3.ledOut[i*3+0] << 16) | (cc3.ledOut[i*3+1]<<24) | (cc3.ledOut[i*3+2]<<8 ) | 0xff );
			CNFGColor( CNFGBGColor );
			CNFGTackRectangle( px, 0, px+dx, 10 );
			px += dx;
		}
		CNFGBGColor = 0x000000ff;

		//Display the image and wait for time to display next frame.
		CNFGSwapBuffers();	
		usleep(10000);	
	}
}
