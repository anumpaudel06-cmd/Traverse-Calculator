/**
 * @format
 */

import React from 'react';
import ReactTestRenderer from 'react-test-renderer';

jest.mock('react-native-safe-area-context', () => {
  const ReactActual = require('react');
  const { View } = require('react-native');
  return {
    SafeAreaProvider: ({ children }: { children: React.ReactNode }) =>
      ReactActual.createElement(View, null, children),
    SafeAreaView: ({ children, style }: { children: React.ReactNode; style?: any }) =>
      ReactActual.createElement(View, { style }, children),
    useSafeAreaInsets: () => ({ top: 0, bottom: 0, left: 0, right: 0 }),
  };
});

import App from '../App';

test('renders Traverse Calculator App cleanly', async () => {
  jest.useFakeTimers();
  let tree: any;
  try {
    await ReactTestRenderer.act(async () => {
      tree = ReactTestRenderer.create(<App />);
      jest.runOnlyPendingTimers();
    });
    expect(tree).toBeDefined();
    const json = JSON.stringify(tree.toJSON());
    expect(json).toContain('CTEVT Traverse Computation');
    expect(json).toContain('1. Observations');
  } finally {
    if (tree) {
      await ReactTestRenderer.act(async () => {
        tree.unmount();
      });
    }
    jest.useRealTimers();
  }
}, 20000);
