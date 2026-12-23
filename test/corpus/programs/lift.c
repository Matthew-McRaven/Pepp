/*

  This program is part of the TACLeBench benchmark suite.
  Version V 2.0

  Name: lift

  Author: Martin Schoeberl, Benedikt Huber

  Function: Lift Controler

  Source: C-Port from http://www.jopdesign.com/doc/jembench.pdf

  Original name: run_lift.c

  Changes: no major functional changes

  License: GPL version 3 or later

*/

/* Modified for Pepp by Matthew McRaven on 2026-12-22, from bench/app/lift of https://github.com/tacle/tacle-bench
   at commit c6a0d73e47bb.

   - Merged liftlibcontrol.h, liftlibcontrol.c, liftlibio.h and liftlibio.c into this file, and reordered the
   definitions, keeping the prototypes of the remaining forward calls.
   - Removed every #include, include guard, `_Pragma` annotation and extern declaration, the prototypes which the new
     order makes redundant, and the section comments of the removed lines.
   - Replaced empty parameter lists with `(void)`.
   - Declared lift_simio_led, lift_checksum and val in lift_ctrl_set_vals as long, since val packs 18 bits, which
     exceed a 16-bit int.
   - Removed lift_return, whose expected value holds only for the all-zero input.
   - Replaced the zero input of lift_main with lift_stimulus, which simulates a car and two button presses, and lowered
     the number of periods from 1001 to 450.
   - Added the function lift_fold, a checksum of the LED words in lift_main, and a main which returns a checksum of
     the outputs and the final state.
   - Added a description of the program.
   - Reformatted with clang-format. */

// Runs a lift controller while a simulated car rides one floor up and back down.

/* Global variables */
int lift_ctrl_io_in[10] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
int lift_ctrl_io_out[4] = {0, 0, 0, 0};
int lift_ctrl_io_analog[4] = {0, 0, 0, 0};
int lift_ctrl_io_led[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
int lift_ctrl_dly1;
int lift_ctrl_dly2;

/* Simulated hardware */
volatile int lift_simio_in;
volatile int lift_simio_out;
volatile long lift_simio_led;
volatile int lift_simio_adc1;
volatile int lift_simio_adc2;
volatile int lift_simio_adc3;

/* Checksum */
long lift_checksum;

enum lift_Direction { lift_GO_LOAD = 8, lift_GO_TOP = 6, lift_GO_BOTTOM = 7, lift_GO_UP = 4, lift_GO_DOWN = 5 };

enum lift_Sensor { lift_SENS_IMPULS = 0, lift_SENS_TOP = 1, lift_SENS_BOTTOM = 2, lift_SENS_LOAD = 3 };

enum lift_Motor { lift_MOTOR_ON = 0, lift_MOTOR_UP = 1 };

enum lift_Command { lift_CMD_NONE = 0, lift_CMD_TOP = 1, lift_CMD_BOTTOM = 2, lift_CMD_UP = 3, lift_CMD_DOWN = 4 };

/* Global variables */
int lift_levelPos[16];
int lift_one_level;

/**
   Is the counter valid for level positioning?
*/
int lift_cntValid;

/**
   Position absolute or relative<.
*/
int lift_cnt;

/**
   Last stoped level (1..13) if position is absolute else 0.
*/
int lift_level;

/**
   load position in level, 0 means we don't know
*/
int lift_loadLevel;

/**
   we're going TOP or BOTTOM, but stop at load position.
*/
int lift_loadPending;

/**
   we're waiting for the load sensor to go.
*/
int lift_loadSensor;

/**
   cmd keeps the value of the command until the command is finished.
   It is only updated by the switches if it's current value is CMD_NONE.
*/
int lift_cmd;

int lift_timMotor;

int lift_timImp;

/**
   Remember last direction for impuls count after motor off;
*/
int lift_directionUp;

/**
   Last value of impuls sensor.
*/
int lift_lastImp;

int lift_dbgCnt;

/**
   stop value for the counter.
*/
int lift_endCnt;

/* internal prototypes */
int lift_check_run(void);
void lift_wait_for_motor_start(void);
void lift_do_cmd(void);
void lift_do_impulse(int val, int motor, int reset);
void lift_check_cmd(void);
void lift_check_level(void);

void lift_io_init(void) {
  lift_ctrl_dly1 = 0;
  lift_ctrl_dly2 = 0;
}

void lift_ctrl_set_vals(void) {
  long val = 0;
  int i;
  for (i = 4 - 1; i >= 0; --i) {
    val <<= 1;
    val |= lift_ctrl_io_out[i] ? 1 : 0;
  }
  lift_simio_out = val;
  for (i = 14 - 1; i >= 0; --i) {
    val <<= 1;
    val |= lift_ctrl_io_led[i] ? 1 : 0;
  }
  lift_simio_led = val;
  lift_checksum += val;
}

void lift_ctrl_get_vals(void) {
  int i;
  unsigned short int in0 = lift_simio_in;
  unsigned short int in1 = lift_ctrl_dly1;
  unsigned short int in2 = lift_ctrl_dly2;
  lift_ctrl_dly2 = lift_ctrl_dly1;
  lift_ctrl_dly1 = in0;
  /* majority voting for input values
     delays input value change by one period */
  for (i = 0; i < 10; ++i) {
    lift_ctrl_io_in[i] = ((in0 & 1) + (in1 & 1) + (in2 & 1)) > 1;
    in0 >>= 1;
    in1 >>= 1;
    in2 >>= 1;
  }
  lift_ctrl_io_analog[0] = lift_simio_adc1;
  lift_ctrl_io_analog[1] = lift_simio_adc2;
  lift_ctrl_io_analog[2] = lift_simio_adc3;
}

void lift_ctrl_init(void) {
  int i;
  lift_checksum = 0;

  lift_io_init();
  lift_cntValid = 0;
  lift_cnt = 0;
  lift_cmd = lift_CMD_NONE;
  lift_timMotor = 0;
  lift_timImp = 0;
  lift_directionUp = 1;
  lift_lastImp = 0;
  lift_loadLevel = 0;
  lift_loadPending = 0;
  lift_loadSensor = 0;
  i = 0;
  lift_levelPos[i++] = 0;
  lift_levelPos[i++] = 58;
  lift_levelPos[i++] = 115;
  lift_levelPos[i++] = 173;
  lift_levelPos[i++] = 230;
  lift_levelPos[i++] = 288;
  lift_levelPos[i++] = 346;
  lift_levelPos[i++] = 403;
  lift_levelPos[i++] = 461;
  lift_levelPos[i++] = 518;
  lift_levelPos[i++] = 576;
  lift_levelPos[i++] = 634;
  lift_levelPos[i++] = 691;
  lift_levelPos[i++] = 749;
  lift_levelPos[i++] = 806;
  lift_levelPos[i++] = 864;
  lift_one_level = lift_levelPos[1];
}

void lift_ctrl_loop(void) {
  if (lift_cmd == lift_CMD_NONE) lift_check_cmd();
  else {
    lift_do_impulse(lift_ctrl_io_in[lift_SENS_IMPULS], lift_ctrl_io_out[lift_MOTOR_ON],
                    lift_ctrl_io_in[lift_SENS_BOTTOM]);
    lift_do_cmd();
  }
  lift_check_level();
  lift_ctrl_io_led[13] = (lift_dbgCnt & 0x80) != 0;
  ++lift_dbgCnt;
}

void lift_check_level(void) {
  int i;
  int middle = lift_one_level >> 2;
  if (lift_cntValid) {
    for (lift_level = 1; lift_level < 14; ++lift_level) {
      if (lift_cnt < lift_levelPos[lift_level] - middle) break;
    }
  } else lift_level = 0;
  for (i = 0; i < 14; ++i) lift_ctrl_io_led[i] = (i == lift_level - 1);
}

void lift_check_cmd(void) {
  if (lift_loadPending) {
    if (lift_ctrl_io_in[lift_SENS_BOTTOM]) lift_cmd = lift_CMD_TOP;
  } else if (lift_ctrl_io_in[lift_GO_UP]) {
    if (!lift_ctrl_io_in[lift_SENS_TOP] && lift_level != 14) lift_cmd = lift_CMD_UP;
  } else if (lift_ctrl_io_in[lift_GO_DOWN]) {
    if (!lift_ctrl_io_in[lift_SENS_BOTTOM] && lift_level != 1) lift_cmd = lift_CMD_DOWN;
  } else if (lift_ctrl_io_in[lift_GO_LOAD]) {
    if (lift_loadLevel != 0 && lift_level < lift_loadLevel) lift_cmd = lift_CMD_TOP;
    else lift_cmd = lift_CMD_BOTTOM;
    lift_loadPending = 1;
    lift_loadSensor = 0;
  } else if (lift_ctrl_io_in[lift_GO_TOP]) {
    if (!lift_ctrl_io_in[lift_SENS_TOP]) lift_cmd = lift_CMD_TOP;
  } else if (lift_ctrl_io_in[lift_GO_BOTTOM]) {
    if (!lift_ctrl_io_in[lift_SENS_BOTTOM]) lift_cmd = lift_CMD_BOTTOM;
  }
  if (lift_cmd != lift_CMD_NONE) lift_timMotor = 50;
}

void lift_do_impulse(int val, int motor, int reset) {
  if (val && !lift_lastImp) {
    if (motor || lift_timImp > 0) {
      if (lift_directionUp) ++lift_cnt;
      else --lift_cnt;
    }
  }
  if (reset) {
    lift_cnt = 0;
    lift_cntValid = 1;
  }
  lift_lastImp = val;
  if (lift_timImp > 0) {
    --lift_timImp;
    if (lift_timImp == 0 && lift_cmd != lift_CMD_NONE) lift_cmd = lift_CMD_NONE;
  }
}

void lift_do_cmd(void) {
  int run = 0;
  if (lift_timMotor > 0) lift_wait_for_motor_start();
  else {
    run = lift_check_run();
    if (lift_ctrl_io_out[lift_MOTOR_ON] && !run) {
      /* motor stopped: */
      lift_cmd = 99;
      lift_timImp = 50;
    }
    lift_ctrl_io_out[lift_MOTOR_ON] = run;
  }
}

void lift_wait_for_motor_start(void) {
  int newLevel = 0;
  --lift_timMotor;
  lift_directionUp = (lift_cmd == lift_CMD_UP || lift_cmd == lift_CMD_TOP);
  lift_ctrl_io_out[lift_MOTOR_UP] = lift_directionUp;
  if (!lift_cntValid) {
    lift_cnt = 0; /* use relative counter */
    if (lift_cmd == lift_CMD_UP) lift_endCnt = lift_one_level;
    else lift_endCnt = -lift_one_level;
  } else {
    lift_endCnt = lift_cnt;
    newLevel = -99;
    if (lift_cmd == lift_CMD_UP) newLevel = lift_level + 1;
    else if (lift_cmd == lift_CMD_DOWN) newLevel = lift_level - 1;
    --newLevel; /* lift_level is one based */
    if (newLevel >= 0 && newLevel < 14) lift_endCnt = lift_levelPos[newLevel];
  }
}

int lift_check_run(void) {
  if (lift_cmd == lift_CMD_UP) {
    if (lift_cnt < lift_endCnt - 1 && !lift_ctrl_io_in[lift_SENS_TOP]) return 1;
  } else if (lift_cmd == lift_CMD_DOWN) {
    if (lift_cnt > lift_endCnt + 1 && !lift_ctrl_io_in[lift_SENS_BOTTOM]) return 1;
  } else if (lift_cmd == lift_CMD_TOP) {
    if (lift_loadPending && lift_ctrl_io_in[lift_SENS_LOAD]) {
      /* we are at lift_load position */
      lift_loadLevel = lift_level;
      lift_loadPending = 0;
      return 0;
    }
    if (!lift_ctrl_io_in[lift_SENS_TOP]) return 1;
    /* safe fallback if lift_load sensor does not work */
    lift_loadPending = 0;
  } else if (lift_cmd == lift_CMD_BOTTOM) {
    if (lift_loadPending) {
      if (lift_loadSensor) {
        if (!lift_ctrl_io_in[lift_SENS_LOAD]) {
          lift_loadSensor = 0;
          /* we are at lift_load position */
          lift_loadPending = 0;
          lift_loadLevel = lift_level;
          return 0;
        }
      }
      lift_loadSensor = lift_ctrl_io_in[lift_SENS_LOAD];
    }
    if (!lift_ctrl_io_in[lift_SENS_BOTTOM]) return 1;
  }
  return 0;
}

/*
  Initialization- and return-value-related functions
*/

void lift_init(void) {
  unsigned int i;
  unsigned char *p;
  volatile char bitmask = 0;

  /*
    Apply volatile XOR-bitmask to entire input array.
  */
  p = (unsigned char *)&lift_ctrl_io_in[0];
  for (i = 0; i < sizeof(lift_ctrl_io_in); ++i, ++p) *p ^= bitmask;

  p = (unsigned char *)&lift_ctrl_io_out[0];
  for (i = 0; i < sizeof(lift_ctrl_io_out); ++i, ++p) *p ^= bitmask;

  p = (unsigned char *)&lift_ctrl_io_analog[0];
  for (i = 0; i < sizeof(lift_ctrl_io_analog); ++i, ++p) *p ^= bitmask;

  p = (unsigned char *)&lift_ctrl_io_led[0];
  for (i = 0; i < sizeof(lift_ctrl_io_led); ++i, ++p) *p ^= bitmask;

  lift_checksum = 0;
  lift_ctrl_init();
}

/*
  Algorithm core functions
*/

void lift_controller(void) {
  lift_ctrl_get_vals();
  lift_ctrl_loop();
  lift_ctrl_set_vals();
}

/*
  Main functions
*/

#define LIFT_PERIODS 450
// The number of periods for which a passenger holds a button.
#define LIFT_PRESS_PERIODS 4
// The first period of the down button press, after the ride up ends.
#define LIFT_DOWN_PRESS_PERIOD 220
// The number of periods for which the car coasts after the motor stops.
#define LIFT_COAST_PERIODS 4

// The car's height in half impulses, measured from the bottom sensor and negative below it.
static int lift_car_height;
// The change of lift_car_height per period of movement, 1 up and -1 down.
static int lift_car_step;
// The number of periods left for the car to coast after the motor stops.
static int lift_car_coast_periods;
static unsigned short lift_led_checksum;

// Moves the car according to the motor outputs, and returns the period's sensor and button bits.
static int lift_stimulus(int period) {
  if (lift_simio_out & (1 << lift_MOTOR_ON)) {
    lift_car_step = lift_simio_out & (1 << lift_MOTOR_UP) ? 1 : -1;
    lift_car_coast_periods = LIFT_COAST_PERIODS;
    lift_car_height += lift_car_step;
  } else if (lift_car_coast_periods > 0) {
    --lift_car_coast_periods;
    lift_car_height += lift_car_step;
  }
  return (lift_car_height & 1) << lift_SENS_IMPULS | (lift_car_height <= 0) << lift_SENS_BOTTOM |
         (period < LIFT_PRESS_PERIODS) << lift_GO_UP |
         (period >= LIFT_DOWN_PRESS_PERIOD && period < LIFT_DOWN_PRESS_PERIOD + LIFT_PRESS_PERIODS) << lift_GO_DOWN;
}

static unsigned short lift_fold(unsigned short checksum, unsigned short value) {
  return (unsigned short)(checksum * 31 + value);
}

void lift_main(void) {
  int i = 0;
  while (1) {
    lift_simio_in = lift_stimulus(i);
    lift_simio_adc1 = 0;
    lift_simio_adc2 = 0;
    lift_simio_adc3 = 0;
    /* run lift_controller */
    lift_controller();
    lift_led_checksum = lift_fold(lift_led_checksum, (unsigned short)lift_simio_led);
    if (i++ >= LIFT_PERIODS - 1) break;
  }
}

int main(void) {
  lift_init();
  lift_main();

  unsigned short checksum = lift_led_checksum;
  checksum = lift_fold(checksum, (unsigned short)lift_checksum);
  checksum = lift_fold(checksum, (unsigned short)(lift_checksum >> 16));
  checksum = lift_fold(checksum, lift_cnt);
  checksum = lift_fold(checksum, lift_level);
  checksum = lift_fold(checksum, lift_cmd);
  checksum = lift_fold(checksum, lift_endCnt);
  checksum = lift_fold(checksum, lift_cntValid);
  checksum = lift_fold(checksum, lift_directionUp);
  checksum = lift_fold(checksum, lift_dbgCnt);
  checksum = lift_fold(checksum, lift_car_height);
  return checksum & 0x7FFF;
}
