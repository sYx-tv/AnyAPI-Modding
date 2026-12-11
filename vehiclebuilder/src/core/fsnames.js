// Mod folders under "AnyAPI and Modding" that write part definition JSON,
// and the mod each belongs to (for the parts list badges).
export const MOD_FOLDER_NAMES = {
  Turbo: 'AnyVehicleOverhaul', Dyno: 'AnyVehicleOverhaul', Rotary: 'AnyVehicleOverhaul', AnyMoto: 'AnyVehicleOverhaul',
  AnyCVT: 'AnyVehicleOverhaul', GpsPart: 'AnyVehicleOverhaul', AnyEngineParts: 'AnyVehicleOverhaul',
};
export function modNameForFolder(folder) { return MOD_FOLDER_NAMES[folder] || folder; }
