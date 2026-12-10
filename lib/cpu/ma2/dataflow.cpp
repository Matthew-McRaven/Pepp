#include "dataflow.hpp"
#include "settings/palette.hpp"

namespace {
using pepp::ConnectionArray;
using pepp::Connections;
void one_byte_connections(ConnectionArray &arr, const pep::uarch::ControlWord &mc, quint8 memory_cycle) {
  using enum Connections;
  using S = pep::uarch::Signal;
  static const auto enabled = (int)pepp::settings::PaletteRole::BaseRole;
  static const auto disabled = (int)pepp::settings::PaletteRole::MidRole;
  static const auto primary = (int)pepp::settings::PaletteRole::CircuitPrimaryRole;
  static const auto secondary = (int)pepp::settings::PaletteRole::CircuitSecondaryRole;
  static const auto tertiary = (int)pepp::settings::PaletteRole::CircuitTertiaryRole;
  static const auto quaternary = (int)pepp::settings::PaletteRole::CircuitQuaternaryRole;

  // We are rendering the next line of microcode which has not yet been executed.
  // So, we need to predict the next state of the bus to highlight it correctly.
  // When neither memory signal is active, the bus will transition to cycle 0 on the next clock.
  // Otherwise, it will be incremented by one.
  if (!(mc.get(S::MemRead) || mc.get(S::MemWrite))) memory_cycle = 0;
  else memory_cycle += 1;

  arr.fill((int)enabled);
  arr[(int)Bus_A] = mc.is_enabled(S::A) ? primary : enabled;
  arr[(int)Bus_B] = mc.is_enabled(S::B) ? primary : enabled;
  arr[(int)Bus_NZVC2CMux] = secondary;
  arr[(int)Clock_Load] = mc.is_enabled(S::LoadCk) ? enabled : disabled;
  arr[(int)Clock_MAR] = mc.is_enabled(S::MARCk) ? enabled : disabled;
  arr[(int)Clock_S] = mc.is_enabled(S::SCk) ? enabled : disabled;
  arr[(int)Clock_C] = mc.is_enabled(S::CCk) ? enabled : disabled;
  arr[(int)Clock_V] = mc.is_enabled(S::VCk) ? enabled : disabled;
  arr[(int)Clock_Z] = mc.is_enabled(S::ZCk) ? enabled : disabled;
  arr[(int)Clock_N] = mc.is_enabled(S::NCk) ? enabled : disabled;
  arr[(int)Clock_MDR] = mc.is_enabled(S::MDRCk) ? enabled : disabled;
  arr[(int)Sel_MemWrite] = mc.is_enabled(S::MemWrite) ? enabled : disabled;
  arr[(int)Sel_MemRead] = mc.is_enabled(S::MemRead) ? enabled : disabled;
  arr[(int)Sel_C] = mc.is_enabled(S::C) ? enabled : disabled;
  arr[(int)Sel_B] = mc.is_enabled(S::B) ? enabled : disabled;
  arr[(int)Sel_A] = mc.is_enabled(S::A) ? enabled : disabled;
  arr[(int)Sel_Mux_A] = mc.is_enabled(S::AMux) ? enabled : disabled;
  arr[(int)Sel_ALU] = mc.is_enabled(S::ALU) ? enabled : disabled;
  arr[(int)Sel_Mux_CS] = mc.is_enabled(S::CSMux) ? enabled : disabled;
  arr[(int)Sel_Andz] = mc.is_enabled(S::AndZ) ? enabled : disabled;
  arr[(int)Wire_AndZ2Z] = mc.is_enabled(S::AndZ) ? enabled : disabled;
  arr[(int)Sel_Mux_C] = mc.is_enabled(S::CMux) ? enabled : disabled;
  arr[(int)Sel_Mux_MDR] = mc.is_enabled(S::MDRMux) ? enabled : disabled;
  arr[(int)Bus_MDR2AMux] = mc.is_enabled(S::AMux) && mc.get(S::AMux) == 0 ? secondary : enabled;
  arr[(int)Bus_MDR2Data] = tertiary;
  arr[(int)Bus_MAR2Address] = secondary;
  if (memory_cycle == 0) arr[(int)Bus_Address] = enabled, arr[(int)Bus_Data] = enabled;
  // TODO: if read, data = quaternary. If write, data=Bus_MDR2Data=tertiary?
  else arr[(int)Bus_Address] = secondary, arr[(int)Bus_Data] = tertiary;

  if (mc.is_enabled(S::ALU)) arr[(int)Bus_ALU2CMux] = quaternary, arr[(int)Wire_ALU_NZVC] = enabled;
  else arr[(int)Bus_ALU2CMux] = enabled, arr[(int)Wire_ALU_NZVC] = disabled;
  // Depends on Bus_ALU2CMux, Bus_NZVC2CMux
  if (mc.is_enabled(S::CMux)) {
    arr[(int)Bus_C] = mc.get(S::CMux) == 1 ? arr[(int)Bus_ALU2CMux] : arr[(int)Bus_NZVC2CMux];
  } else arr[(int)Bus_C] = enabled;
  // Depends on Bus_Data
  if (mc.get(S::MemRead) && memory_cycle == 3) arr[(int)Bus_Data2MDRMux] = arr[(int)Bus_Data];
  else arr[(int)Bus_Data2MDRMux] = enabled;
  // Depends on Bus_Data2MDRMux, Bus_C
  if (mc.is_enabled(S::MDRMux)) {
    if (mc.get(S::MDRMux) == 1) arr[(int)Bus_MDRMux2MDR] = arr[(int)Bus_C];
    else arr[(int)Bus_MDRMux2MDR] = arr[(int)Bus_Data2MDRMux];
  } else arr[(int)Bus_MDRMux2MDR] = enabled;
  // Depends on Bus_A, Bus_MDR2AMux
  if (mc.is_enabled(S::AMux)) {
    arr[(int)Bus_AMux2ALU] = mc.get(S::AMux) == 0 ? arr[(int)Bus_MDR2AMux] : arr[(int)Bus_A];
  } else arr[(int)Bus_AMux2ALU] = enabled;
}

void two_byte_connections(ConnectionArray &arr, const pep::uarch::ControlWord &mc, quint8 memory_cycle) {
  using enum Connections;
  using S = pep::uarch::Signal;
  static const auto enabled = (int)pepp::settings::PaletteRole::BaseRole;
  static const auto disabled = (int)pepp::settings::PaletteRole::MidRole;
  static const auto primary = (int)pepp::settings::PaletteRole::CircuitPrimaryRole;
  static const auto secondary = (int)pepp::settings::PaletteRole::CircuitSecondaryRole;
  static const auto tertiary = (int)pepp::settings::PaletteRole::CircuitTertiaryRole;
  static const auto quaternary = (int)pepp::settings::PaletteRole::CircuitQuaternaryRole;

  // We are rendering the next line of microcode which has not yet been executed.
  // So, we need to predict the next state of the bus to highlight it correctly.
  // When neither memory signal is active, the bus will transition to cycle 0 on the next clock.
  // Otherwise, it will be incremented by one.
  if (!(mc.get(S::MemRead) || mc.get(S::MemWrite))) memory_cycle = 0;
  else memory_cycle += 1;

  arr.fill((int)enabled);
  arr[(int)Bus_A] = mc.is_enabled(S::A) ? primary : enabled;
  arr[(int)Bus_B] = mc.is_enabled(S::B) ? primary : enabled;
  arr[(int)Bus_NZVC2CMux] = tertiary;
  arr[(int)Clock_Load] = mc.is_enabled(S::LoadCk) ? enabled : disabled;
  arr[(int)Clock_MAR] = mc.is_enabled(S::MARCk) ? enabled : disabled;
  arr[(int)Clock_S] = mc.is_enabled(S::SCk) ? enabled : disabled;
  arr[(int)Clock_C] = mc.is_enabled(S::CCk) ? enabled : disabled;
  arr[(int)Clock_V] = mc.is_enabled(S::VCk) ? enabled : disabled;
  arr[(int)Clock_Z] = mc.is_enabled(S::ZCk) ? enabled : disabled;
  arr[(int)Clock_N] = mc.is_enabled(S::NCk) ? enabled : disabled;
  arr[(int)Clock_MDRE] = mc.is_enabled(S::MDRECk) ? enabled : disabled;
  arr[(int)Clock_MDRO] = mc.is_enabled(S::MDROCk) ? enabled : disabled;
  arr[(int)Sel_MemWrite] = mc.is_enabled(S::MemWrite) ? enabled : disabled;
  arr[(int)Sel_MemRead] = mc.is_enabled(S::MemRead) ? enabled : disabled;
  arr[(int)Sel_C] = mc.is_enabled(S::C) ? enabled : disabled;
  arr[(int)Sel_B] = mc.is_enabled(S::B) ? enabled : disabled;
  arr[(int)Sel_A] = mc.is_enabled(S::A) ? enabled : disabled;
  arr[(int)Sel_Mux_A] = mc.is_enabled(S::AMux) ? enabled : disabled;
  arr[(int)Sel_ALU] = mc.is_enabled(S::ALU) ? enabled : disabled;
  arr[(int)Sel_Mux_CS] = mc.is_enabled(S::CSMux) ? enabled : disabled;
  arr[(int)Sel_Andz] = mc.is_enabled(S::AndZ) ? enabled : disabled;
  arr[(int)Wire_AndZ2Z] = mc.is_enabled(S::AndZ) ? enabled : disabled;
  arr[(int)Sel_Mux_C] = mc.is_enabled(S::CMux) ? enabled : disabled;
  arr[(int)Sel_Mux_MDRE] = mc.is_enabled(S::MDREMux) ? enabled : disabled;
  arr[(int)Sel_Mux_MDRO] = mc.is_enabled(S::MDROMux) ? enabled : disabled;
  arr[(int)Sel_Mux_EO] = mc.is_enabled(S::EOMux) ? enabled : disabled;
  arr[(int)Sel_Mux_MAR] = mc.is_enabled(S::MARMux) ? enabled : disabled;
  arr[(int)Bus_MDRE2Data] = tertiary;
  arr[(int)Bus_MDRO2Data] = tertiary;
  arr[(int)Bus_MAR2Address] = secondary;
  if (memory_cycle == 0) arr[(int)Bus_Address] = enabled, arr[(int)Bus_Data] = enabled;
  // TODO: if read, data = quaternary. If write, data=Bus_MDR2Data?
  else arr[(int)Bus_Address] = secondary, arr[(int)Bus_Data] = tertiary;
  if (mc.is_enabled(S::ALU)) arr[(int)Bus_ALU2CMux] = quaternary, arr[(int)Wire_ALU_NZVC] = enabled;
  else arr[(int)Bus_ALU2CMux] = enabled, arr[(int)Wire_ALU_NZVC] = disabled;

  if ((mc.is_enabled(S::MARMux) && mc.get(S::MARMux) == 0 && mc.get(S::MARCk)) ||
      (mc.is_enabled(S::EOMux) && mc.get(S::EOMux) == 1)) {
    arr[(int)Bus_MDRO2EOMux] = secondary;
  } else arr[(int)Bus_MDRO2EOMux] = enabled;
  if ((mc.is_enabled(S::MARMux) && mc.get(S::MARMux) == 0 && mc.get(S::MARCk)) ||
      (mc.is_enabled(S::EOMux) && mc.get(S::EOMux) == 0)) {
    arr[(int)Bus_MDRE2EOMux] = tertiary;
  } else arr[(int)Bus_MDRE2EOMux] = enabled;

  // Depends on Bus_MDRO2EOMux, Bus_MDRE2EOMux, Bus_A, Bus_B
  if (mc.is_enabled(S::MARMux)) {
    if (mc.get(S::MARMux) == 0) {
      arr[(int)Bus_MARMux2MARA] = arr[(int)Bus_MDRO2EOMux];
      arr[(int)Bus_MARMux2MARB] = arr[(int)Bus_MDRE2EOMux];
    } else {
      arr[(int)Bus_MARMux2MARA] = arr[(int)Bus_A];
      arr[(int)Bus_MARMux2MARB] = arr[(int)Bus_B];
    }
  }
  // Depends on Bus_MDRO2EOMux, Bus_MDRE2EOMux
  if (mc.is_enabled(S::EOMux)) {
    arr[(int)Bus_EOMux2AMux] = mc.get(S::EOMux) == 1 ? arr[(int)Bus_MDRO2EOMux] : arr[(int)Bus_MDRE2EOMux];
  } else arr[(int)Bus_EOMux2AMux] = enabled;
  // Depends on Bus_ALU2CMux, Bus_NZVC2CMux
  if (mc.is_enabled(S::CMux)) {
    arr[(int)Bus_C] = mc.get(S::CMux) == 1 ? arr[(int)Bus_ALU2CMux] : arr[(int)Bus_NZVC2CMux];
  } else arr[(int)Bus_C] = enabled;
  // Depends on Bus_Data
  if (mc.is_enabled(S::MemRead) && memory_cycle == 3)
    arr[(int)Bus_Data2MDREMux] = arr[(int)Bus_Data2MDROMux] = arr[(int)Bus_Data];
  else arr[(int)Bus_Data2MDREMux] = arr[(int)Bus_Data2MDROMux] = enabled;
  // Depends on Bus_Data, Bus_C
  if (mc.is_enabled(S::MDREMux)) {
    if (mc.get(S::MDREMux) == 1) arr[(int)Bus_MDREMux2MDRE] = arr[(int)Bus_C];
    else arr[(int)Bus_MDREMux2MDRE] = arr[(int)Bus_Data2MDREMux];
  } else arr[(int)Bus_MDREMux2MDRE] = enabled;
  if (mc.is_enabled(S::MDROMux)) {
    if (mc.get(S::MDROMux) == 1) arr[(int)Bus_MDROMux2MDRO] = arr[(int)Bus_C];
    else arr[(int)Bus_MDROMux2MDRO] = arr[(int)Bus_Data2MDROMux];
  } else arr[(int)Bus_MDROMux2MDRO] = enabled;
  // Depends on Bus_A, Bus_EOMux2AMux
  if (mc.is_enabled(S::AMux)) {
    if (mc.get(S::AMux) == 1) arr[(int)Bus_AMux2ALU] = arr[(int)Bus_A];
    else if (mc.is_enabled(S::EOMux)) arr[(int)Bus_AMux2ALU] = arr[(int)Bus_EOMux2AMux];
    else arr[(int)Bus_AMux2ALU] = enabled;
  } else arr[(int)Bus_AMux2ALU] = enabled;
}
} // namespace

void pepp::connections_for(ConnectionArray &arr, const pep::uarch::Description &datapath,
                           const pep::uarch::ControlWord &mc, quint8 memory_cycle) {
  if (datapath.data_bus_bytes == 1) one_byte_connections(arr, mc, memory_cycle);
  else two_byte_connections(arr, mc, memory_cycle);
}

pepp::ConnectionsHolder::ConnectionsHolder(QObject *parent) : QObject(parent) {
  c.fill((int)pepp::settings::PaletteRole::BaseRole);
}
