"use strict";
const readline = require("node:readline");
const { spawn } = require("node:child_process");
const { report } = require("./checks.cjs");

class Native {
  constructor(filename) {
    this.child = spawn(filename, [], { stdio: ["pipe", "pipe", "pipe"], windowsHide: true });
    this.waiting = [];
    this.stderr = "";
    this.closed = false;
    this.child.stderr.on("data", data => (this.stderr = (this.stderr + data).slice(-65536)));
    readline.createInterface({ input: this.child.stdout }).on("line", line => {
      const item = this.waiting.shift();
      if (item) {
        clearTimeout(item.timer);
        try {
          item.resolve(JSON.parse(line));
        } catch (error) {
          item.reject(error);
        }
      }
    });
    this.child.on("error", error => this.fail(error));
    this.child.on("exit", (code, signal) => {
      if (!this.closed) this.fail(new Error(`Native CLI exited ${code}/${signal}: ${this.stderr}`));
    });
  }
  fail(error) {
    for (const item of this.waiting) {
      clearTimeout(item.timer);
      item.reject(error);
    }
    this.waiting = [];
  }
  request(value) {
    ++report.nativeRequests;
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => {
        this.fail(new Error("Native CLI response timeout"));
        this.child.kill();
      }, 15000);
      this.waiting.push({ resolve, reject, timer });
      this.child.stdin.write(JSON.stringify(value) + "\n", error => {
        if (error) this.fail(error);
      });
    });
  }
  close() {
    this.closed = true;
    this.child.stdin.end();
  }
}

module.exports = Native;
