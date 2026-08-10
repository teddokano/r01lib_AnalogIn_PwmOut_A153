/** main.cpp
 *
 *  PwmOut クラス テスト – FRDM-MCXA153
 *
 *  FlexPWM0 (PWM1〜PWM6 = P3_6〜P3_11) にPWM波形を出力し、
 *  シリアル (VCOM 115200 baud) に設定値を出力する。
 *
 *  確認方法:
 *    PWM1〜PWM6 (P3_6〜P3_11) をオシロスコープ/DMM/LED+抵抗で観測し、
 *    表示される period / duty と実波形が一致することを確認する。
 *
 *  | 論理ピン | 物理ピン | submodule | channel |
 *  |----------|----------|-----------|---------|
 *  | PWM1     | P3_6     | sm0       | A       |
 *  | PWM2     | P3_7     | sm0       | B       |
 *  | PWM3     | P3_8     | sm1       | A       |
 *  | PWM4     | P3_9     | sm1       | B       |
 *  | PWM5     | P3_10    | sm2       | A       |
 *  | PWM6     | P3_11    | sm2       | B       |
 *
 *  @author Tedd OKANO
 *
 *  Released under the MIT license
 */

#include	"r01lib.h"

PwmOut	pwm1( PWM1 );	//  P3_6  / sm0 chA
PwmOut	pwm2( PWM2 );	//  P3_7  / sm0 chB
PwmOut	pwm3( PWM3 );	//  P3_8  / sm1 chA
PwmOut	pwm4( PWM4 );	//  P3_9  / sm1 chB
PwmOut	pwm5( PWM5 );	//  P3_10 / sm2 chA
PwmOut	pwm6( PWM6 );	//  P3_11 / sm2 chB

constexpr float	PERIOD_MS	= 20.0f;	//  default period for the demo
constexpr float	STEP_PERIOD	= 0.02f;	//  breathing loop tick [s]

static void print_header( void )
{
	printf( "\r\n" );
	printf( "==============================================\r\n" );
	printf( "  FRDM-MCXA153  PwmOut  test\r\n" );
	printf( "==============================================\r\n" );
}

static void print_setting( const char *label, PwmOut &pwm )
{
	printf( "  %-4s  duty=%.3f\r\n", label, (double)pwm.read() );
}

int main( void )
{
	print_header();

	//  ── テスト 1: period()/pulsewidth()/write()/read()/operator ──────
	printf( "[1] period() / pulsewidth() / write() / read() / operator\r\n" );

	pwm1.period_ms( 20 );
	pwm1.write( 0.5f );
	printf( "  pwm1.period_ms(20); pwm1.write(0.5f);  -> read() = %.3f\r\n", (double)pwm1.read() );

	pwm1.pulsewidth_us( 5000 );	//  5ms of a 20ms period = 25%
	printf( "  pwm1.pulsewidth_us(5000);              -> read() = %.3f\r\n", (double)pwm1.read() );

	pwm1 = 0.75f;	//  operator=()
	float	implicit	= pwm1;	//  operator float()
	printf( "  pwm1 = 0.75f;                          -> (float)pwm1 = %.3f\r\n", (double)implicit );
	printf( "\r\n" );

	//  ── テスト 2: 全チャネルに固定duty設定 ────────────────────────────
	printf( "[2] all channels, fixed duty (period = %.0f ms)\r\n", (double)PERIOD_MS );
	pwm1.period_ms( (int)PERIOD_MS ); pwm1.write( 0.10f );
	pwm2.period_ms( (int)PERIOD_MS ); pwm2.write( 0.25f );
	pwm3.period_ms( (int)PERIOD_MS ); pwm3.write( 0.50f );
	pwm4.period_ms( (int)PERIOD_MS ); pwm4.write( 0.75f );
	pwm5.period_ms( (int)PERIOD_MS ); pwm5.write( 0.90f );
	pwm6.period_ms( (int)PERIOD_MS ); pwm6.write( 1.00f );

	print_setting( "PWM1", pwm1 );
	print_setting( "PWM2", pwm2 );
	print_setting( "PWM3", pwm3 );
	print_setting( "PWM4", pwm4 );
	print_setting( "PWM5", pwm5 );
	print_setting( "PWM6", pwm6 );
	printf( "\r\n" );

	//  ── テスト 3: 周期共有の確認 (sm0 = PWM1/PWM2) ────────────────────
	//  period()はsubmodule単位で共有されるハードウェア仕様（バグではない）。
	//  PWM2側でperiod()を呼ぶと、PWM1オブジェクト自身のread()/period管理は
	//  変化しないが、実際のハードウェアのVAL1レジスタ（周期カウンタ）は
	//  sm0全体で書き換わるため、PWM1の実出力周期も追従して変わる。
	printf( "[3] period() is shared per submodule (sm0 = PWM1/PWM2)\r\n" );
	pwm1.period_ms( 20 ); pwm1.write( 0.5f );
	printf( "  pwm1.period_ms(20)  -> sm0 VAL1 (raw tick count) = %u\r\n",
	        (unsigned)FLEXPWM0->SM[ 0 ].VAL1 );

	pwm2.period_ms( 5 ); pwm2.write( 0.5f );
	printf( "  pwm2.period_ms(5)   -> sm0 VAL1 (raw tick count) = %u  (changed! PWM1's real period followed)\r\n",
	        (unsigned)FLEXPWM0->SM[ 0 ].VAL1 );
	printf( "\r\n" );

	//  ── テスト 4: 連続 breathing (全チャネル同時フェード) ─────────────
	printf( "[4] continuous breathing on all 6 channels (period = %.0f ms)\r\n", (double)PERIOD_MS );
	printf( "----------------------------------------------\r\n" );

	pwm1.period_ms( (int)PERIOD_MS );
	pwm2.period_ms( (int)PERIOD_MS );
	pwm3.period_ms( (int)PERIOD_MS );
	pwm4.period_ms( (int)PERIOD_MS );
	pwm5.period_ms( (int)PERIOD_MS );
	pwm6.period_ms( (int)PERIOD_MS );

	PwmOut	*ch[]	= { &pwm1, &pwm2, &pwm3, &pwm4, &pwm5, &pwm6 };

	float	duty	= 0.0f;
	float	step	= 0.02f;
	
	while ( true )
	{
		for ( int i = 0; i < 6; i++ )
			ch[ i ]->write( duty );

		printf( "  duty = %.2f\r", (double)duty );

		duty	+= step;
		if ( duty >= 1.0f || duty <= 0.0f )
			step	= -step;

		wait( STEP_PERIOD );
	}
}
