import { Platform, StyleSheet, Text, TextInput, View } from 'react-native';
import MapView, { Marker } from 'react-native-maps';

type MapSectionProps = {
  backendBase: string;
  onChangeBackendBase: (value: string) => void;
  mapLat: number;
  mapLng: number;
  markerTitle: string;
  markerSubtitle?: string;
  selectedTagLabel: string;
  hasGoogleMapsApiKey: boolean;
  mapSummary: string;
  showLocalhostWarning: boolean;
};

export function MapSection({
  backendBase,
  onChangeBackendBase,
  mapLat,
  mapLng,
  markerTitle,
  markerSubtitle,
  selectedTagLabel,
  hasGoogleMapsApiKey,
  mapSummary,
  showLocalhostWarning,
}: MapSectionProps) {
  return (
    <View className="rounded-2xl bg-material-card border border-material-line p-3 gap-2.5">
      <Text className="text-material-text text-[17px] font-bold">3) Tag Location Map</Text>
      <Text className="text-material-muted text-xs">Show position from backend or phone location while scanning tag.</Text>
      <View className="rounded-lg bg-blue-50 border border-blue-200 px-3 py-2">
        <Text className="text-blue-900 text-xs font-semibold">Tracking Tag</Text>
        <Text className="text-blue-700 text-sm font-bold">{selectedTagLabel}</Text>
      </View>
      <TextInput
        className="bg-slate-50 text-slate-900 border border-slate-300 rounded-lg px-3 py-2"
        placeholder="Backend API base"
        placeholderTextColor="#94a3b8"
        value={backendBase}
        onChangeText={onChangeBackendBase}
        autoCapitalize="none"
      />
      {Platform.OS === 'android' && !hasGoogleMapsApiKey ? (
        <View style={styles.placeholder}>
          <Text className="text-slate-600 text-xs">Google Maps disabled: API key not configured yet.</Text>
        </View>
      ) : (
        <MapView
          style={styles.map}
          initialRegion={{
            latitude: mapLat,
            longitude: mapLng,
            latitudeDelta: 0.01,
            longitudeDelta: 0.01,
          }}
          region={{
            latitude: mapLat,
            longitude: mapLng,
            latitudeDelta: 0.01,
            longitudeDelta: 0.01,
          }}
        >
          <Marker coordinate={{ latitude: mapLat, longitude: mapLng }} title={markerTitle} description={markerSubtitle} />
        </MapView>
      )}
      <Text className="text-slate-600 text-xs">{mapSummary}</Text>
      <View className="rounded-lg bg-slate-50 border border-slate-200 px-3 py-2">
        <Text className="text-slate-700 text-xs font-medium">Current Pin</Text>
        <Text className="text-slate-600 text-xs">
          {mapLat.toFixed(6)}, {mapLng.toFixed(6)}
        </Text>
      </View>
      {showLocalhostWarning ? (
        <Text className="text-amber-700 text-xs">
          On iPhone, 127.0.0.1 points to the phone itself. Use your backend LAN IP instead.
        </Text>
      ) : null}
    </View>
  );
}

const styles = StyleSheet.create({
  map: {
    width: '100%',
    height: 260,
    borderRadius: 12,
  },
  placeholder: {
    width: '100%',
    height: 260,
    borderRadius: 12,
    borderWidth: 1,
    borderColor: '#cbd5e1',
    alignItems: 'center',
    justifyContent: 'center',
    backgroundColor: '#f8fafc',
    paddingHorizontal: 12,
  },
});
