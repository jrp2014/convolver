// SPDX-License-Identifier: GPL-2.0-or-later
// Per-system tabs on the user-guide website (DOC-64). The build wraps each
// run of macOS, Windows and Linux sections in a platform-tabs block; this
// turns each block into tabs. Choosing a system chooses it on every page,
// and a link to a heading in another tab opens that tab. Without scripts
// the page shows every section, as GitHub does.
(function () {
  'use strict';
  var KEY = 'convolver-system';

  function guess() {
    var platform = (navigator.userAgentData && navigator.userAgentData.platform) || navigator.platform || '';
    if (/mac/i.test(platform)) return 'macOS';
    if (/win/i.test(platform)) return 'Windows';
    if (/linux/i.test(platform)) return 'Linux';
    return null;
  }

  function stored() {
    try { return window.localStorage.getItem(KEY); } catch (e) { return null; }
  }

  function remember(system) {
    try { window.localStorage.setItem(KEY, system); } catch (e) { /* private browsing */ }
  }

  function show(block, system) {
    var tabs = block.querySelectorAll(':scope > .platform-tab');
    var buttons = block.querySelectorAll(':scope > .platform-tab-bar > button');
    var found = false;
    tabs.forEach(function (tab) { if (tab.dataset.system === system) found = true; });
    if (!found) system = tabs[0].dataset.system;
    tabs.forEach(function (tab) { tab.hidden = tab.dataset.system !== system; });
    buttons.forEach(function (button) {
      var on = button.dataset.system === system;
      button.setAttribute('aria-selected', on ? 'true' : 'false');
      button.tabIndex = on ? 0 : -1;
    });
  }

  function showEverywhere(system) {
    document.querySelectorAll('.platform-tabs').forEach(function (block) { show(block, system); });
  }

  function openTarget() {
    var id;
    try { id = decodeURIComponent(window.location.hash.slice(1)); } catch (e) { return; }
    var target = id && document.getElementById(id);
    var tab = target && target.closest('.platform-tab');
    if (tab) {
      showEverywhere(tab.dataset.system);
      target.scrollIntoView();
    }
  }

  document.addEventListener('DOMContentLoaded', function () {
    var blocks = document.querySelectorAll('.platform-tabs');
    blocks.forEach(function (block, number) {
      var bar = document.createElement('div');
      bar.className = 'platform-tab-bar';
      bar.setAttribute('role', 'tablist');
      bar.setAttribute('aria-label', 'System');
      block.querySelectorAll(':scope > .platform-tab').forEach(function (tab, index) {
        var button = document.createElement('button');
        button.type = 'button';
        button.textContent = tab.dataset.system;
        button.dataset.system = tab.dataset.system;
        button.setAttribute('role', 'tab');
        tab.setAttribute('role', 'tabpanel');
        tab.id = tab.id || 'platform-tab-' + number + '-' + index;
        button.id = tab.id + '-button';
        button.setAttribute('aria-controls', tab.id);
        tab.setAttribute('aria-labelledby', button.id);
        button.addEventListener('click', function () {
          remember(tab.dataset.system);
          // Earlier sections can change height. Keep this tab in view.
          var top = bar.getBoundingClientRect().top;
          showEverywhere(tab.dataset.system);
          window.scrollBy(0, bar.getBoundingClientRect().top - top);
        });
        button.addEventListener('keydown', function (event) {
          var all = Array.prototype.slice.call(bar.children);
          var here = all.indexOf(button);
          var moves = { ArrowRight: here + 1, ArrowLeft: here - 1, Home: 0, End: all.length - 1 };
          if (!(event.key in moves)) return;
          event.preventDefault();
          var next = all[(moves[event.key] + all.length) % all.length];
          next.focus();
          next.click();
        });
        bar.appendChild(button);
      });
      block.insertBefore(bar, block.firstChild);
    });
    if (blocks.length) {
      showEverywhere(stored() || guess() || 'macOS');
      openTarget();
      window.addEventListener('hashchange', openTarget);
      // A link to the heading already in the address bar changes no hash.
      document.addEventListener('click', function (event) {
        var link = event.target.closest && event.target.closest('a[href^="#"]');
        if (link && link.getAttribute('href') === window.location.hash) {
          window.setTimeout(openTarget, 0);
        }
      });
    }
  });
})();
