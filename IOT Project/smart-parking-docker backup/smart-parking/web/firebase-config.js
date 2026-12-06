// Replace these values with the Web app configuration from Firebase Console.
// Keep this file free of server secrets. Firebase web config is not a secret.
export const firebaseConfig = {
  apiKey: 'replace-me',
  authDomain: 'replace-me.firebaseapp.com',
  projectId: 'smart-parking-demo',
  storageBucket: 'replace-me.appspot.com',
  messagingSenderId: 'replace-me',
  appId: 'replace-me',
};

// For emulator development, use the hostname serving this page. This works
// both on localhost and from a phone opening the laptop's LAN IP.
export const useEmulators = true;
export const emulatorPorts = {
  auth: 9099,
  firestore: 8080,
  functions: 5001,
};
