# LLM for the Flipper Zero

Ask questions to tiny language models that run on the Flipper Zero itself.

<p align="center">
  <img src="docs/demo.gif" alt="A question to the model GPIO, and its answer">
</p>

It is an external application for the official firmware. The models answer without a phone nor a
network, and they can be wrong: check what matters.

## Use

- Choose a model: each one knows a single subject.
- Write a question in English, of 47 characters at most, and press the ask key. Holding the delete key
  erases faster.
- Scroll the answer with up and down. Back goes to the question, which can be edited or replaced.

A model is a `.tlm` file. The ones copied to `apps_data/llm` on the SD card are added to the list, and
take the place of the ones of the application that have the same name.

## Screenshots

| | |
| --- | --- |
| ![The list of the models](docs/screenshots/models.png) | ![A question to the model GPIO](docs/screenshots/question.png) |
| ![The answer of the model GPIO](docs/screenshots/answer.png) | ![An answer of the model Sub-GHz](docs/screenshots/rolling-code.png) |

## Models

They come from [goabonga/flipper-llm](https://huggingface.co/goabonga/flipper-llm) on the Hugging Face
Hub, and are trained by [hf-models](https://github.com/goabonga/hf-models).

Every week, the pipeline `models` takes the ones that changed there and proposes them as a pull request.
By hand, `scripts/update-models.py` does the same in the working tree. `models.json` keeps the commit of
the Hub that was read last, and the scores of the models.

The pull request compares the scores. When one is lower than before, it starts with a warning, and an
issue stays open until it is merged. An issue also tells that the pipeline failed.

## Development

You need [uv](https://docs.astral.sh/uv/) to build the application, and a C compiler to test it on the
computer.

- `make sdk`: get the SDK of the last official firmware
- `make all`: build `dist/llm.fap`
- `make launch`: install and start it on a Flipper connected with USB
- `make test`: run the tests, and every model, on the computer
- `make format-check` and `make lint`: check the sources, with clang-format and clang-tidy
- `make shellcheck`, `make test-scripts` and `make workflows`: check the scripts and the pipelines

## Releases

A push to `main` runs the pipeline `main`: it signs the commits that are not, tests, and releases the
application when it changed. The release holds `llm.fap`, its checksum and its build provenance.

The pipelines need three secrets: `GH_PAT`, `GPG_PRIVATE_KEY` and `GPG_PASSPHRASE`.

## Flipper catalog

The [catalog](https://github.com/flipperdevices/flipper-application-catalog) builds the application from
this repository. `scripts/catalog-manifest.py` prints its `manifest.yml`, which goes to
`applications/Tools/llm` there, with a pull request for each version.

The screenshots of `docs/screenshots` go with it. They have to be taken with the button of qFlipper, and
not be modified: the catalog refuses any other image.

## License

[MIT](LICENSE). The inference is derived from [llama2.c](https://github.com/karpathy/llama2.c).
